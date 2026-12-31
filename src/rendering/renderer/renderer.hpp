// Forward HDR renderer. Frame order: sky LUTs → cascaded shadows → planar reflection → depth prepass → SSAO →
// opaque (depth EQUAL) → sky → water → particles → TAA/DoF/bloom/tone map. There is one sun and an IBL cube, so
// forward shading with a full prepass avoids a G-buffer and keeps foliage overdraw cheap.
#pragma once
#include <array>
#include <cstring>
#include <future>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "engine/assets/assets.hpp"
#include "rendering/gl.hpp"
#include "environment/world.hpp"

namespace wl::render {

struct Camera {
    glm::vec3 pos{0};
    glm::mat4 view{1.f};
    glm::mat4 proj{1.f};     // reversed-Z infinite perspective; includes TAA/lens shear
    glm::mat4 projNoJitter{1.f};
    float nearZ = .1f;
    float fovY = 1.f;
    float preExposure = 1e-4f;  // H: signal per cd/m2
    float frameIndex = 0;
    glm::vec2 jitterPx{0};
    glm::mat4 prevViewProj{1.f};  // for TAA reprojection
};

glm::mat4 reversedInfinitePerspective(float fovY, float aspect, float nearZ);

// One skinned draw for this frame.
struct AnimalDraw {
    assets::GpuModel* model = nullptr;
    glm::mat4 world{1.f};
    int jointOffset = 0;
    float tint = .5f;
    int lod = 0;
    glm::vec3 center{0};
    float radius = 2.f;
    int id = 0;   // photo subject id
    glm::vec3 coat{1.f};       // species colour grade
    float furLen = 0.f;        // metres; 0 = no shells (birds)
    uint32_t noFurMask = 0;    // joints that stay bare (antlers, hooves)
};

struct Frustum {
    glm::vec4 planes[5];
    bool sphere(glm::vec3 c, float r) const {
        for (auto& p : planes)
            if (glm::dot(glm::vec3(p), c) + p.w < -r) return false;
        return true;
    }
    static Frustum fromViewProj(const glm::mat4& vp);
};

// Per-size render targets; the game has one for the screen and one for captured photographs.
struct Targets {
    int w = 0, h = 0;
    gl::Texture hdr, depth, sceneCopy, ao, aoBlur, history[2], dofOut, resolved;
    std::vector<gl::Texture> bloom;
    gl::Framebuffer fbHdr, fbDepthOnly, fbAo, fbAoBlur, fbHistory[2], fbDof, fbResolved;
    std::vector<gl::Framebuffer> fbBloom;
    int historyIdx = 0;
    bool historyValid = false;
    void create(int width, int height);
    // Only what the final "develop" pass needs: the HDR image and its bloom chain (no depth, AO, TAA history or DoF buffers).
    // About 9 bytes per pixel instead of 74, so a 3840x2560 photograph can be assembled in about 90 MB.
    void createLean(int width, int height);
};

struct DrawStats {
    int drawCalls = 0;
    int instances = 0;
    int visibleTrees = 0;
    int animalsDrawn = 0;
    int grassPatches = 0;
    long long triangles = 0;
};

struct PassTimers {
    gl::GpuTimer shadow, reflection, prepass, ssao, opaque, water, post;
    void init() { for (gl::GpuTimer* x : {&shadow, &reflection, &prepass, &ssao, &opaque, &water, &post}) x->init(); }
    float frameGpuMs() const { return shadow.ms() + reflection.ms() + prepass.ms() + ssao.ms() + opaque.ms() + water.ms() + post.ms(); }
};

struct RenderOptions {
    bool shadows = true;        // re-render the cascades
    bool reflection = true;
    bool particles = true;
    bool ssao = true;
    int quality = 2;            // 0 low, 1 medium, 2 high
    bool extraLow = false;      // Sprint 3: the "Extra Low" preset (quality 0 plus half-resolution rendering, shorter LODs, thinner grass)
    int shadowCascades = 4;     // 1..4. Fewer cascades shorten the shadow distance and skip the far, most expensive ones
    float cascadeAspect = 0.f;  // aspect ratio the shadow cascades are fitted to; 0 = the target's. A photograph rendered in tiles
                                // sets the whole frame's aspect, so every tile uses the same shadow maps.
    bool lensCascades = false;  // fit cascades around the focus distance for telephoto views
    float focusM = 50.f;
    float grassClearRadius = 0.f;
    float shutterTimeOffset = 0.f;  // sub-frame time within the exposure (seconds): advances wind & water
};

// Ring of three regions in a persistently mapped buffer. Uploads never stall on data the GPU is still reading.
struct StreamBuffer {
    gl::Buffer buf;
    uint8_t* ptr = nullptr;
    size_t region = 0;
    int idx = 0;
    GLsync fences[3]{};
    GLuint binding = 0;
    void create(size_t regionBytes, GLuint bindingPoint);
    void nextFrame();     // fences the finished region, waits only if the GPU is 3 frames behind
    void write(size_t offset, const void* data, size_t n) const { memcpy(ptr + region * idx + offset, data, n); }
    void bindSub(size_t offset, size_t n) const { glBindBufferRange(GL_SHADER_STORAGE_BUFFER, binding, buf.id, GLintptr(region * idx + offset), GLsizeiptr(n)); }
};

class Renderer {
public:
    bool init(assets::AssetCache& assets, world::World& world);
    void shutdown();

    // Sky LUT + env cube. Call once a frame (internally throttled).
    void updateSky(const world::Environment& env, bool force);
    void uploadPoses(const std::vector<glm::mat4>& palette);
    void beginFrame();

    void renderScene(const Camera& cam, Targets& t, const world::Environment& env, const std::vector<AnimalDraw>& animals, const RenderOptions& opt);

    // Writes per-subject visibility ids into R8 for photograph analysis.
    gl::Texture idMask, idDepth;
    gl::Framebuffer fbId;
    void renderIdMask(const Camera& cam, const std::vector<AnimalDraw>& animals, bool testAgainstScene, const gl::Texture* sceneDepth);

    // --- post (post.cpp) ---
    struct PostParams {
        bool taa = true;
        bool dof = false;
        float focusM = 10.f, cocScale = 0.f, maxCocPx = 0.f;
        glm::vec3 wbGains{1.f};
        float gain = 1.f;
        float noiseSigma = 0.f;
        float seed = 0.f;
        float bloom = .035f;
        float vignette = 0.f;
        float sharpen = .3f;
        bool clipWarn = false;
        float time = 0.f;
    };
    void postProcess(const Camera& cam, Targets& t, const PostParams& p, GLuint outputFbo, int outW, int outH, GLuint overrideColor = 0);
    float meterEv100() const { return meterEv_; }        // reflected-light reading of the last metered frame
    void updateMeter(Targets& t, float preExposure);

    // Focus depth probe: read back scene depth (median of a 5 x 5 window) at a normalised screen point, asynchronously. The camera
    // reads it only when the player presses F; nothing focuses from it by itself.
    void requestDepthProbe(Targets& t, glm::vec2 uv, float nearZ);
    float probedDistance() const { return probeDist_; }

    DrawStats stats;
    PassTimers timers;
    size_t vramEstimate() const;

    // Diagnostics for the animal passes. Off by default. When on, every animal draw in the depth prepass and in the
    // colour pass is wrapped in an occlusion query, so a missing animal can be traced to submission, frustum culling
    // or the depth test. Results are read back immediately (blocking), so this is for scripted diagnosis only.
    // The extra counts are re-draws of the same animal in the prepass with one piece of state relaxed at a time:
    // noCull = depth test on, face culling off; noDepth = culling on, depth test off; raw = both off;
    // vertexOnly = the subject-id program (no texture, no discard) with both off, which isolates the vertex stage.
    struct AnimalPassDiag { int id = 0; bool inFrustum = false; unsigned prepassSamples = 0, colorSamples = 0;
                            unsigned noCullSamples = 0, noDepthSamples = 0, rawSamples = 0, vertexOnlySamples = 0; int indexCount = 0; };
    bool diagAnimals = false;
    std::vector<AnimalPassDiag> animalDiag;
    unsigned diagTerrainSamples = 0;   // control: samples the terrain prepass produced in the same frame
    // Reads `count` joint matrices of the region used by the last frame back from the GPU buffer (diagnosis only).
    void diagReadJoints(int firstMatrix, int count, glm::mat4* out) const {
        glGetNamedBufferSubData(jointSsbo.buf.id, GLintptr(jointSsbo.region * size_t(jointSsbo.idx) + size_t(firstMatrix) * sizeof(glm::mat4)), GLsizeiptr(size_t(count) * sizeof(glm::mat4)), out);
    }

    const world::World* worldPtr() const { return world_; }
    std::string lastError;
    void setUbo(const Camera& cam, const glm::mat4 shadow[4], glm::vec4 cascades, const world::Environment& env, const glm::vec4& clip, float aspect, int w, int h, float timeOffset);

private:
    friend class RendererAccess;
    struct DrawCmd {
        assets::GpuModel* model = nullptr;
        int lod = 0;                 // 0/1 mesh, 2 impostor
        int groupIndex = 0;
        int offset = 0, count = 0;
        float wind = 0;
    };
    struct GroupRuntime {
        assets::GpuModel* model = nullptr;
        // Cells of instances.
        struct Cell { glm::vec3 center; float radius; int first, count; };
        std::vector<Cell> cells;
        std::vector<world::InstanceData> sorted;
        gl::Texture impAlbedo, impNormal;
        bool hasImpostor = false;
    };
    enum ViewKind { kViewMain = 0, kViewReflect = 1, kViewShadow0 = 2 };

    assets::AssetCache* assets_ = nullptr;
    world::World* world_ = nullptr;

    // Programs
    gl::Program pMesh, pMeshDepth, pMeshShadow, pSkin, pSkinDepth, pSkinShadow;
    gl::Program pImp, pImpDepth, pImpShadow, pBake;
    gl::Program pTerrain, pTerrainDepth, pTerrainShadow;
    gl::Program pGrass, pGrassDepth, pFur;
    gl::Program pSky, pSkyView, pEnvCube, pWater, pSsao, pSsaoBlur, pTaa, pBloom, pDof, pComposite, pMeter, pParticles, pIdSkin, pBlitTerrainShadow;
    bool loadPrograms();

    gl::Buffer ubo;
    StreamBuffer instanceSsbo, jointSsbo, nodeSsbo, patchSsbo;
    size_t instanceHead_ = 0;
    size_t nodeHead_ = 0, patchHead_ = 0;

    // Shadow
    gl::Texture shadowMap;
    gl::Framebuffer fbShadow;
    glm::mat4 lightVP_[4]{};
    glm::mat4 lightVPCull_[4]{};   // same slice, but only as deep toward the sun as a tree's shadow can reach: for culling casters
    glm::vec4 cascadeSplits_{0};
    int shadowLayersDrawn_ = 4;   // cascades drawn last frame
    float liteShading_ = 0.f;     // 1 on the Low preset: the cheaper shading paths in the shaders (FrameUBO uMisc.y)
    bool extraLow_ = false;       // the Extra Low preset: shorter LODs and thinner, shorter-range grass than Low
    void computeCascades(const Camera& cam, const glm::vec3& sun, const RenderOptions& opt, float aspect);
    void shadowPass(const world::Environment& env, const std::vector<AnimalDraw>& animals, const Camera& cam, const RenderOptions& opt);

    // Sky
    gl::Texture skyView, envCube, cloudNoise, whiteTex;
    gl::Framebuffer fbSkyView, fbEnv;
    gl::VertexArray emptyVao;
    int envCountdown_ = 0;
    void buildCloudNoise();
    // Heightfield sun visibility, ray-marched on a worker thread whenever the sun has moved appreciably.
    gl::Texture hillShadow;
    std::future<std::vector<uint8_t>> hillJob_;
    glm::vec3 hillSun_{0};
    void updateHillShadow(const glm::vec3& sun, bool force);

    // Terrain
    gl::Texture heightTex, maskTex, farHeightTex, layersC, layersN, layersO, macroCore, macroFar;
    gl::Buffer gridVbo, gridEbo, farGridVbo, farGridEbo, waterVbo, waterEbo;
    gl::VertexArray gridVao, farGridVao, waterVao;
    int gridIndexCount_ = 0, farIndexCount_ = 0, waterIndexCount_ = 0;
    void initTerrain();
    void drawTerrain(const glm::mat4& vp, const glm::vec3& eye, gl::Program& prog, float lodScale, bool includeFar, const glm::mat4* lightVP);

    // Vegetation
    std::vector<GroupRuntime> runtimes_;
    std::vector<DrawCmd> viewCmds_[6];
    void initVegetation();
    void bakeImpostors(GroupRuntime& g, const world::PlacedGroup& pg);
    void gatherView(int viewIdx, const Frustum& fr, glm::vec3 eye, float lodScale, bool shadowOnly, int cascade);
    void drawInstanced(int viewIdx, gl::Program& mesh, gl::Program& imp, bool shadow, bool colorPass, const glm::mat4* lightVP, const glm::vec3& facing);
    void bindMaterial(const assets::GpuMaterial& m, gl::Program& p);
    void drawGrass(const Camera& cam, gl::Program& prog, int quality, bool reflectionPass);
    void drawAnimals(const std::vector<AnimalDraw>& animals, gl::Program& prog, const glm::mat4* lightVP, const Frustum* fr, int diagPass = -1);
    void drawFur(const Camera& cam, const std::vector<AnimalDraw>& animals, const Frustum& fr, int viewportH);

    // Reflection
    gl::Texture reflColor, reflDepth;
    gl::Framebuffer fbRefl;
    void reflectionPass(const Camera& cam, const world::Environment& env, const std::vector<AnimalDraw>& animals, const RenderOptions& opt, float aspect);

    // Metering
    gl::Texture meterTex;
    gl::Framebuffer fbMeter;
    gl::Buffer meterPbo[3];
    GLsync meterFence_[3]{};
    int meterIdx_ = 0, meterFrame_ = 0;
    float meterEv_ = 12.f;

    // Depth probe
    gl::Buffer probePbo;
    GLsync probeFence_ = nullptr;
    float probeNear_ = .1f;
    float probeDist_ = 50.f;

    glm::vec4 worldToUv_{0};
    float grassClear_ = 0.f;
};

}  // namespace wl::render
