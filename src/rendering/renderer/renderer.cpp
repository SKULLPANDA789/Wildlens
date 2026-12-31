#include "rendering/renderer/renderer.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.hpp"
#include "engine/rng_scatter.hpp"

namespace wl::render {

using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;

struct FrameUboData {
    mat4 view, proj, viewProj, invViewProj, prevViewProj;
    mat4 shadow[4];
    vec4 cascade, camPos, sunDir, sunLux, wind, fog, viewport, exposure, clip, misc;
};

mat4 reversedInfinitePerspective(float fovY, float aspect, float n) {
    float f = 1.f / std::tan(fovY * .5f);
    mat4 m(0.f);
    m[0][0] = f / aspect;
    m[1][1] = f;
    m[2][3] = -1.f;
    m[3][2] = n;   // clip z = n, w = -z_view → depth = n / distance; 1 at the near plane, 0 at infinity
    return m;
}

Frustum Frustum::fromViewProj(const mat4& m) {
    Frustum f;
    vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]), r1(m[0][1], m[1][1], m[2][1], m[3][1]), r3(m[0][3], m[1][3], m[2][3], m[3][3]), r2(m[0][2], m[1][2], m[2][2], m[3][2]);
    f.planes[0] = r3 + r0;
    f.planes[1] = r3 - r0;
    f.planes[2] = r3 + r1;
    f.planes[3] = r3 - r1;
    f.planes[4] = r2;  // reversed-Z near plane (z >= 0 in clip)
    for (auto& p : f.planes) {
        float l = glm::length(vec3(p));
        if (l > 1e-9f) p /= l;
    }
    return f;
}

void Targets::create(int width, int height) {
    w = width; h = height;
    auto mk = [](gl::Texture& t, GLenum fmt, int W, int H, GLenum filter = GL_LINEAR, int mips = 1) {
        t.create2D(fmt, W, H, mips);
        t.params(filter, GL_LINEAR, GL_CLAMP_TO_EDGE);
    };
    mk(hdr, GL_RGBA16F, w, h);
    mk(sceneCopy, GL_RGBA16F, w, h);
    mk(resolved, GL_RGBA16F, w, h);
    mk(dofOut, GL_RGBA16F, w, h);
    depth.create2D(GL_DEPTH_COMPONENT32F, w, h);
    depth.params(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
    mk(ao, GL_R8, w / 2, h / 2);
    mk(aoBlur, GL_R8, w / 2, h / 2);
    mk(history[0], GL_RGBA16F, w, h);
    mk(history[1], GL_RGBA16F, w, h);
    fbHdr.create(); fbHdr.color(0, hdr); fbHdr.depth(depth); fbHdr.check("hdr");
    fbDepthOnly.create(); fbDepthOnly.depth(depth);
    glNamedFramebufferDrawBuffer(fbDepthOnly.id, GL_NONE);
    fbAo.create(); fbAo.color(0, ao);
    fbAoBlur.create(); fbAoBlur.color(0, aoBlur);
    fbHistory[0].create(); fbHistory[0].color(0, history[0]);
    fbHistory[1].create(); fbHistory[1].color(0, history[1]);
    fbDof.create(); fbDof.color(0, dofOut);
    fbResolved.create(); fbResolved.color(0, resolved);
    bloom.clear(); fbBloom.clear();
    bloom.resize(5); fbBloom.resize(5);
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < 5; i++) {
        mk(bloom[i], GL_R11F_G11F_B10F, std::max(bw, 2), std::max(bh, 2));
        fbBloom[i].create(); fbBloom[i].color(0, bloom[i]);
        bw /= 2; bh /= 2;
    }
    historyValid = false;
}

void StreamBuffer::create(size_t regionBytes, GLuint bindingPoint) {
    region = (regionBytes + 255) & ~size_t(255);
    binding = bindingPoint;
    GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    buf.create(region * 3, nullptr, flags);
    ptr = static_cast<uint8_t*>(glMapNamedBufferRange(buf.id, 0, GLsizeiptr(region * 3), flags));
    bindSub(0, region);
}
void StreamBuffer::nextFrame() {
    fences[idx] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    idx = (idx + 1) % 3;
    if (fences[idx]) {
        glClientWaitSync(fences[idx], GL_SYNC_FLUSH_COMMANDS_BIT, 2000000000);
        glDeleteSync(fences[idx]);
        fences[idx] = nullptr;
    }
    bindSub(0, region);
}

void Targets::createLean(int width, int height) {
    w = width; h = height;
    auto mk = [](gl::Texture& t, GLenum fmt, int W, int H) {
        t.create2D(fmt, W, H, 1);
        t.params(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    };
    mk(hdr, GL_RGBA16F, w, h);
    fbHdr.create(); fbHdr.color(0, hdr); fbHdr.check("leanHdr");
    bloom.clear(); fbBloom.clear();
    bloom.resize(5); fbBloom.resize(5);
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < 5; i++) {
        mk(bloom[i], GL_R11F_G11F_B10F, std::max(bw, 2), std::max(bh, 2));
        fbBloom[i].create(); fbBloom[i].color(0, bloom[i]);
        bw /= 2; bh /= 2;
    }
    historyValid = false;
}

bool Renderer::loadPrograms() {
    bool ok = true;
    ok &= pMesh.load("mesh.vert", "mesh.frag");
    ok &= pMeshDepth.load("mesh.vert", "mesh.frag", {"DEPTH_ONLY"});
    ok &= pMeshShadow.load("mesh.vert", "mesh.frag", {"DEPTH_ONLY", "SHADOW_PASS"});
    ok &= pSkin.load("mesh.vert", "mesh.frag", {"SKINNED"});
    ok &= pSkinDepth.load("mesh.vert", "mesh.frag", {"SKINNED", "DEPTH_ONLY"});
    ok &= pSkinShadow.load("mesh.vert", "mesh.frag", {"SKINNED", "DEPTH_ONLY", "SHADOW_PASS"});
    ok &= pImp.load("impostor.vert", "impostor.frag");
    ok &= pImpDepth.load("impostor.vert", "impostor.frag", {"DEPTH_ONLY"});
    ok &= pImpShadow.load("impostor.vert", "impostor.frag", {"DEPTH_ONLY", "SHADOW_PASS"});
    ok &= pBake.load("mesh.vert", "impostor_bake.frag", {"SHADOW_PASS"});
    ok &= pTerrain.load("terrain.vert", "terrain.frag");
    ok &= pTerrainDepth.load("terrain.vert", "terrain.frag", {"DEPTH_ONLY"});
    ok &= pTerrainShadow.load("terrain.vert", "terrain.frag", {"DEPTH_ONLY", "SHADOW_PASS"});
    ok &= pGrass.load("grass.vert", "grass.frag");
    ok &= pGrassDepth.load("grass.vert", "grass.frag", {"DEPTH_ONLY"});
    ok &= pFur.load("mesh.vert", "fur.frag", {"SKINNED", "FUR"});
    ok &= pSky.load("fullscreen.vert", "sky.frag");
    ok &= pEnvCube.load("fullscreen.vert", "sky.frag", {"ENV_CUBE"});
    ok &= pSkyView.load("fullscreen.vert", "skyview.frag");
    ok &= pWater.load("water.vert", "water.frag");
    ok &= pSsao.load("fullscreen.vert", "ssao.frag");
    ok &= pSsaoBlur.load("fullscreen.vert", "ssao_blur.frag");
    ok &= pTaa.load("fullscreen.vert", "taa.frag");
    ok &= pBloom.load("fullscreen.vert", "bloom.frag");
    ok &= pDof.load("fullscreen.vert", "dof.frag");
    ok &= pComposite.load("fullscreen.vert", "composite.frag");
    ok &= pMeter.load("fullscreen.vert", "meter.frag");
    ok &= pParticles.load("particles.vert", "particles.frag");
    ok &= pIdSkin.load("mesh.vert", "id.frag", {"SKINNED"});
    return ok;
}

bool Renderer::init(assets::AssetCache& assets, world::World& world) {
    assets_ = &assets;
    world_ = &world;
    if (!loadPrograms()) { lastError = gl::lastShaderError(); return false; }
    ubo.create(sizeof(FrameUboData));
    instanceSsbo.create(40 * 1024 * 1024, 1);
    jointSsbo.create(64 * 2048, 2);
    nodeSsbo.create(2 * 1024 * 1024, 3);
    patchSsbo.create(1024 * 1024, 4);
    emptyVao.create();
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo.id);

    // Reversed-Z with [0,1] clip: much better depth precision from 10 cm to the far mountains.
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glClearDepth(0.0);
    glEnable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    uint32_t w = 0xFFFFFFFF;
    whiteTex.create2D(GL_RGBA8, 1, 1);
    glTextureSubImage2D(whiteTex.id, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &w);
    whiteTex.params(GL_NEAREST, GL_NEAREST);

    shadowMap.create2DArray(GL_DEPTH_COMPONENT32F, 2048, 2048, 4);
    shadowMap.params(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glTextureParameteri(shadowMap.id, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(shadowMap.id, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    fbShadow.create();
    glNamedFramebufferDrawBuffer(fbShadow.id, GL_NONE);

    skyView.create2D(GL_RGBA16F, 192, 108);
    skyView.params(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    fbSkyView.create(); fbSkyView.color(0, skyView);
    envCube.createCube(GL_RGBA16F, 64, 7);
    glTextureParameteri(envCube.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(envCube.id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    fbEnv.create();
    buildCloudNoise();
    hillShadow.create2D(GL_R8, 1024, 1024);
    hillShadow.params(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);

    reflColor.create2D(GL_RGBA16F, 960, 540);
    reflColor.params(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    reflDepth.create2D(GL_DEPTH_COMPONENT32F, 960, 540);
    reflDepth.params(GL_NEAREST, GL_NEAREST);
    fbRefl.create(); fbRefl.color(0, reflColor); fbRefl.depth(reflDepth); fbRefl.check("reflection");

    meterTex.create2D(GL_RG16F, 64, 36, 7);
    meterTex.params(GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR);
    fbMeter.create(); fbMeter.color(0, meterTex);
    for (auto& b : meterPbo) { b.create(16, nullptr, GL_CLIENT_STORAGE_BIT | GL_MAP_READ_BIT); }
    probePbo.create(256, nullptr, GL_CLIENT_STORAGE_BIT | GL_MAP_READ_BIT);   // room for the 5 x 5 depth window of requestDepthProbe

    idMask.create2D(GL_R8, 960, 640);
    idMask.params(GL_NEAREST, GL_NEAREST);
    idDepth.create2D(GL_DEPTH_COMPONENT32F, 960, 640);
    idDepth.params(GL_NEAREST, GL_NEAREST);
    fbId.create(); fbId.color(0, idMask); fbId.depth(idDepth); fbId.check("id");

    initTerrain();
    initVegetation();
    if (gl::shadersFailed()) { lastError = gl::lastShaderError(); return false; }
    return true;
}

void Renderer::shutdown() {}

size_t Renderer::vramEstimate() const {
    return gl::Texture::totalBytes + ubo.size + instanceSsbo.buf.size + jointSsbo.buf.size + nodeSsbo.buf.size + patchSsbo.buf.size + (assets_ ? assets_->modelBytes : 0);
}

// A/B switch for the Sprint 3 Low-preset optimisations: WL_OPT_OFF=lite,tshadow turns them off (they are on by default), so one build can
// be measured with and without each of them in the same session. Inert unless the variable is set.
static bool optOff(const char* what) {
    static const char* v = std::getenv("WL_OPT_OFF");
    return v && std::strstr(v, what);
}

void Renderer::beginFrame() {
    instanceHead_ = 0;
    nodeHead_ = 0;
    patchHead_ = 0;
    instanceSsbo.nextFrame();
    jointSsbo.nextFrame();
    nodeSsbo.nextFrame();
    patchSsbo.nextFrame();
    stats = {};
}

void Renderer::uploadPoses(const std::vector<mat4>& palette) {
    if (!palette.empty()) jointSsbo.write(0, palette.data(), std::min(palette.size() * sizeof(mat4), jointSsbo.region));
}

void Renderer::setUbo(const Camera& cam, const mat4 shadow[4], vec4 cascades, const world::Environment& env, const vec4& clip, float aspect, int w, int h, float timeOffset) {
    FrameUboData d;
    d.view = cam.view;
    d.proj = cam.proj;
    d.viewProj = cam.proj * cam.view;
    d.invViewProj = glm::inverse(d.viewProj);
    d.prevViewProj = cam.prevViewProj;
    for (int i = 0; i < 4; i++) d.shadow[i] = shadow ? shadow[i] : mat4(1.f);
    d.cascade = cascades;
    d.camPos = vec4(cam.pos, cam.nearZ);
    float t = float(env.time) + timeOffset;
    d.sunDir = vec4(env.sunDir, t);
    d.sunLux = vec4(env.sunLux, env.cloudCover);
    d.wind = vec4(env.windDir, env.windStrength, t);
    d.fog = vec4(env.fogDensity, env.fogFalloff, env.fogBase, env.rain);
    d.viewport = vec4(w, h, 1.f / w, 1.f / h);
    float ambient = 1.f;
    d.exposure = vec4(cam.preExposure, ambient, env.wetness, aspect);
    d.clip = clip;
    d.misc = vec4(cam.frameIndex, liteShading_, 0.f, 1.f);
    glNamedBufferSubData(ubo.id, 0, sizeof d, &d);
}

// --- shadows ----------------------------------------------------------------------------------
void Renderer::computeCascades(const Camera& cam, const vec3& sun, const RenderOptions& opt, float aspect) {
    float splits[4] = {14.f, 48.f, 170.f, 620.f};
    // Fewer cascades: the last one drawn reaches as far as the pair above it did; the unused ones get a vanishing range so the
    // shader never selects them (beyond the last cascade the sun is treated as unshadowed, and the hill-shadow map still
    // darkens ridges).
    const int nc = std::clamp(opt.shadowCascades, 1, 4);
    if (nc == 3) { splits[0] = 14.f; splits[1] = 48.f; splits[2] = 150.f; splits[3] = 150.1f; }
    if (nc == 2) { splits[0] = 18.f; splits[1] = 70.f; splits[2] = 70.1f; splits[3] = 70.2f; }
    if (nc == 1) { splits[0] = 40.f; splits[1] = 40.1f; splits[2] = 40.2f; splits[3] = 40.3f; }
    if (opt.lensCascades && cam.fovY < glm::radians(18.f) && nc == 4) {
        // Telephoto: most of the frame sits around the focus plane, so spend the resolution there.
        float f = std::clamp(opt.focusM, 8.f, 400.f);
        splits[0] = f * 1.25f;
        splits[1] = f * 1.9f;
        splits[2] = f * 3.6f;
        splits[3] = std::max(f * 7.f, 620.f);
    }
    float tanH = std::tan(cam.fovY * .5f), tanW = tanH * aspect;
    mat4 invView = glm::inverse(cam.view);
    float prev = cam.nearZ;
    for (int c = 0; c < 4; c++) {
        float n = prev, fz = splits[c];
        prev = fz * .92f;
        // Fit a stable bounding sphere around this frustum slice.
        vec3 centerV(0, 0, -(n + fz) * .5f);
        float k = tanW * tanW + tanH * tanH;
        // Optimal sphere for a frustum slice (closed form).
        float zc = -std::min(fz, (fz + n) * .5f * (1.f + k));
        centerV = vec3(0, 0, zc);
        float radius = glm::length(vec3(tanW * fz, tanH * fz, -fz) - centerV);
        radius = std::max(radius, glm::length(vec3(tanW * n, tanH * n, -n) - centerV));
        vec3 center = vec3(invView * vec4(centerV, 1.f));
        const float texels = 2048.f;
        float worldPerTexel = radius * 2.f / texels;
        // Light basis; snapped to texels to avoid edge crawling while the camera moves.
        vec3 up = std::abs(sun.y) > .99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
        mat4 lightView = glm::lookAtRH(vec3(0), -sun, up);
        vec3 lc = vec3(lightView * vec4(center, 1.f));
        lc.x = std::floor(lc.x / worldPerTexel) * worldPerTexel;
        lc.y = std::floor(lc.y / worldPerTexel) * worldPerTexel;
        mat4 lightViewCentered = glm::translate(mat4(1.f), -vec3(lc.x, lc.y, 0.f)) * lightView;
        // Depth range: wide enough to catch hills and tall trees between the sun and the slice.
        const float back = 900.f;
        mat4 ortho = glm::orthoRH_ZO(-radius, radius, -radius, radius, -lc.z - radius - back, -lc.z + radius + 120.f);
        lightVP_[c] = ortho * lightViewCentered;
        // Which trees and animals can shadow this slice at all: a caster of height H only reaches ground within H / tan(sun
        // elevation) of itself, so casters further toward the sun than that are not worth drawing. (Terrain keeps the full depth
        // range above, so hills still shade the glen.) At the fixed daylight elevation (about 30 degrees) this cuts the 900 m tube to 80 m.
        const float casterHeight = 34.f;   // the tallest pines
        float elev = std::asin(std::clamp(sun.y, 0.f, 1.f));
        float backCasters = std::clamp(casterHeight / std::tan(std::max(elev, glm::radians(2.f))), 80.f, back);
        mat4 orthoCull = glm::orthoRH_ZO(-radius, radius, -radius, radius, -lc.z - radius - backCasters, -lc.z + radius + 120.f);
        lightVPCull_[c] = orthoCull * lightViewCentered;
        cascadeSplits_[c] = fz;
    }
}

void Renderer::shadowPass(const world::Environment& env, const std::vector<AnimalDraw>& animals, const Camera& cam, const RenderOptions& opt) {
    timers.shadow.begin();
    glBindFramebuffer(GL_FRAMEBUFFER, fbShadow.id);
    glViewport(0, 0, 2048, 2048);
    glDepthMask(GL_TRUE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glClearDepth(1.0);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.f);
    glDisable(GL_CULL_FACE);
    // Cull trees far beyond the cascade only; shadow casters outside the frustum still matter.
    vec3 facing = cam.pos + env.sunDir * 8000.f;
    const int nc = std::clamp(opt.shadowCascades, 1, 4);
    // Layers that are no longer drawn are cleared to "fully lit" once, when the count drops, so nothing stale is ever sampled.
    if (nc < shadowLayersDrawn_) {
        for (int c = nc; c < 4; c++) { fbShadow.depthLayer(shadowMap, c); glClear(GL_DEPTH_BUFFER_BIT); }
    }
    shadowLayersDrawn_ = nc;
    for (int c = 0; c < nc; c++) {
        fbShadow.depthLayer(shadowMap, c);
        glClear(GL_DEPTH_BUFFER_BIT);
        Frustum fr = Frustum::fromViewProj(lightVPCull_[c]);   // casters that can reach this slice (see computeCascades)
        // Coarser tree meshes in the shadow maps on the lower presets: a shadow does not need the leaf-by-leaf mesh.
        // Low: trees beyond about 13 m cast a billboard shadow, nearer ones use the mid-detail mesh. Medium sits between.
        const float shadowLod = opt.quality == 0 ? .05f : opt.quality == 1 ? .3f : 1.f;
        gatherView(kViewShadow0 + c, fr, cam.pos, (c < 2 ? 1.f : .55f) * shadowLod, true, c);
        pMeshShadow.set("uLightViewProj", lightVP_[c]);
        pImpShadow.set("uLightViewProj", lightVP_[c]);
        pTerrainShadow.set("uLightViewProj", lightVP_[c]);
        pSkinShadow.set("uLightViewProj", lightVP_[c]);
        static const char* skip = std::getenv("WL_SHADOW_SKIP");   // diagnosis only: terrain, trees, animals
        auto skipping = [&](const char* what) { return skip && std::strstr(skip, what); };
        // Low preset: terrain relief casts shadows only in the nearest cascade (the hill-shadow map covers ridges); trees and animals still cast in all.
        const bool lowTerrainSkip = opt.quality == 0 && c >= 1 && !optOff("tshadow");
        if (!skipping("terrain") && !lowTerrainSkip) drawTerrain(lightVP_[c], cam.pos, pTerrainShadow, c == 0 ? 1.f : .5f, false, &lightVP_[c]);
        if (!skipping("trees")) drawInstanced(kViewShadow0 + c, pMeshShadow, pImpShadow, true, false, &lightVP_[c], facing);
        if (c < 3 && !skipping("animals")) drawAnimals(animals, pSkinShadow, &lightVP_[c], &fr);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glClearDepth(0.0);
    glDepthFunc(GL_GEQUAL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    timers.shadow.end();
}

void Renderer::drawAnimals(const std::vector<AnimalDraw>& animals, gl::Program& prog, const mat4* lightVP, const Frustum* fr, int diagPass) {
    (void)lightVP;
    prog.use();
    // diagPass 0 = depth prepass, 1 = colour pass (see Renderer::diagAnimals).
    const bool diag = diagAnimals && diagPass >= 0;
    if (diag && diagPass == 0) animalDiag.clear();
    std::vector<GLuint> queries;
    size_t di = 0;
    for (auto& a : animals) {
        if (!a.model) continue;
        const bool visible = !fr || fr->sphere(a.center, a.radius);
        if (diag && diagPass == 0) animalDiag.push_back({a.id, visible, 0, 0});
        const size_t slot = di++;
        if (!visible) { if (diag) queries.push_back(0); continue; }
        GLuint q = 0;
        if (diag) { glGenQueries(1, &q); glBeginQuery(GL_SAMPLES_PASSED, q); queries.push_back(q); }
        glBindVertexArray(a.model->vao.id);
        prog.set("uModel", a.world);
        prog.set("uJointOffset", a.jointOffset);
        prog.set("uTintValue", a.tint);
        prog.set("uCoat", a.coat);
        const auto& lod = a.model->lods[std::min<size_t>(a.lod, a.model->lods.size() - 1)];
        for (auto& s : lod.subs) {
            bindMaterial(a.model->materials[s.material], prog);
            glDrawElements(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4));
            stats.drawCalls++;
            stats.triangles += s.indexCount / 3;
        }
        if (diag) glEndQuery(GL_SAMPLES_PASSED);
        if (diag && diagPass == 0) {
            // Re-draw with one piece of state relaxed at a time, colour and depth writes off, to find which one rejects the animal.
            auto& e = animalDiag[slot];
            for (auto& s : lod.subs) e.indexCount += int(s.indexCount);
            auto probe = [&](bool idProgram, bool depthTest, bool cull) -> unsigned {
                GLuint pq = 0;
                glGenQueries(1, &pq);
                if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
                if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
                glDepthMask(GL_FALSE);
                if (idProgram) {
                    pIdSkin.use();
                    pIdSkin.set("uDepthTest", 0);
                    pIdSkin.set("uModel", a.world);
                    pIdSkin.set("uJointOffset", a.jointOffset);
                } else {
                    prog.use();
                }
                glBeginQuery(GL_SAMPLES_PASSED, pq);
                for (auto& s : lod.subs) {
                    if (!idProgram) bindMaterial(a.model->materials[s.material], prog);
                    glDrawElements(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4));
                }
                glEndQuery(GL_SAMPLES_PASSED);
                GLuint n = 0;
                glGetQueryObjectuiv(pq, GL_QUERY_RESULT, &n);
                glDeleteQueries(1, &pq);
                return n;
            };
            e.noCullSamples = probe(false, true, false);
            e.noDepthSamples = probe(false, false, true);
            e.rawSamples = probe(false, false, false);
            e.vertexOnlySamples = probe(true, false, false);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_CULL_FACE);
            glDepthMask(GL_TRUE);
            prog.use();
        }
    }
    if (diag) {
        for (size_t i = 0; i < queries.size() && i < animalDiag.size(); i++) {
            GLuint n = 0;
            if (queries[i]) { glGetQueryObjectuiv(queries[i], GL_QUERY_RESULT, &n); glDeleteQueries(1, &queries[i]); }
            (diagPass == 0 ? animalDiag[i].prepassSamples : animalDiag[i].colorSamples) = n;
        }
    }
}

// Shell fur for animals that are large on screen. Telephoto views count: the test uses projected size, not distance.
void Renderer::drawFur(const Camera& cam, const std::vector<AnimalDraw>& animals, const Frustum& fr, int viewportH) {
    pFur.use();
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    for (auto& a : animals) {
        if (!a.model || a.furLen <= 0.f || !fr.sphere(a.center, a.radius)) continue;
        float dist = std::max(glm::distance(a.center, cam.pos), .5f);
        float px = a.radius / dist * cam.proj[1][1] * viewportH * .5f;
        if (px < 55.f) continue;
        int shells = px > 300.f ? 24 : px > 140.f ? 16 : 10;
        glBindVertexArray(a.model->vao.id);
        pFur.set("uModel", a.world);
        pFur.set("uJointOffset", a.jointOffset);
        pFur.set("uTintValue", a.tint);
        pFur.set("uFurLen", a.furLen);
        pFur.set("uCoat", a.coat);
        glProgramUniform1ui(pFur.id, pFur.loc("uNoFurMask"), a.noFurMask);
        pFur.set("uDensity", 620.f);
        for (auto& s : a.model->lods[px > 240.f ? 0 : 1].subs) {
            auto& mt = a.model->materials[s.material];
            bindMaterial(mt, pFur);
            for (int i = 1; i <= shells; i++) {
                pFur.set("uShellT", float(i) / float(shells));
                glDrawElements(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4));
                stats.drawCalls++;
                stats.triangles += s.indexCount / 3;
            }
        }
    }
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
}

// --- reflection -------------------------------------------------------------------------------
void Renderer::reflectionPass(const Camera& cam, const world::Environment& env, const std::vector<AnimalDraw>& animals, const RenderOptions& opt, float aspect) {
    timers.reflection.begin();
    Camera r = cam;
    mat4 flip = glm::scale(mat4(1.f), vec3(1, -1, 1));
    r.view = cam.view * flip;
    r.pos = vec3(cam.pos.x, -cam.pos.y, cam.pos.z);
    r.proj = cam.projNoJitter;
    vec4 clipPlane(0, 1, 0, 0.03f);
    setUbo(r, lightVP_, cascadeSplits_, env, clipPlane, aspect, reflColor.w, reflColor.h, opt.shutterTimeOffset);
    glBindFramebuffer(GL_FRAMEBUFFER, fbRefl.id);
    glViewport(0, 0, reflColor.w, reflColor.h);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glBindTextureUnit(10, whiteTex.id);
    glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CW);
    mat4 vp = r.proj * r.view;
    Frustum fr = Frustum::fromViewProj(vp);
    gatherView(kViewReflect, fr, r.pos, .35f, false, -1);
    drawTerrain(vp, r.pos, pTerrain, .4f, true, nullptr);
    drawInstanced(kViewReflect, pMesh, pImp, false, true, nullptr, r.pos);
    if (opt.quality > 0) drawAnimals(animals, pSkin, nullptr, &fr);
    glFrontFace(GL_CCW);
    glDisable(GL_CLIP_DISTANCE0);
    // Sky, behind everything.
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    pSky.use();
    gl::drawFullscreen();
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    timers.reflection.end();
}

// --- main scene -------------------------------------------------------------------------------
void Renderer::renderScene(const Camera& cam, Targets& t, const world::Environment& env, const std::vector<AnimalDraw>& animals, const RenderOptions& opt) {
    float aspect = float(t.w) / float(t.h);
    grassClear_ = opt.grassClearRadius;
    glBindTextureUnit(8, shadowMap.id);
    glBindTextureUnit(9, envCube.id);
    glBindTextureUnit(11, skyView.id);
    glBindTextureUnit(12, cloudNoise.id);
    glBindTextureUnit(13, hillShadow.id);
    glBindTextureUnit(14, macroCore.id);
    glBindTextureUnit(4, heightTex.id);
    glBindTextureUnit(5, maskTex.id);
    computeCascades(cam, env.sunDir, opt, opt.cascadeAspect > 0.f ? opt.cascadeAspect : aspect);
    liteShading_ = (opt.quality == 0 && !optOff("lite")) ? 1.f : 0.f;   // cheaper shading on the Low preset (shaders: uMisc.y)
    extraLow_ = opt.quality == 0 && opt.extraLow;
    vec4 noClip(0, 0, 0, 1);
    setUbo(cam, lightVP_, cascadeSplits_, env, noClip, aspect, t.w, t.h, opt.shutterTimeOffset);
    if (opt.shadows) shadowPass(env, animals, cam, opt);
    if (opt.reflection) reflectionPass(cam, env, animals, opt, aspect);

    setUbo(cam, lightVP_, cascadeSplits_, env, noClip, aspect, t.w, t.h, opt.shutterTimeOffset);
    mat4 vp = cam.proj * cam.view;
    Frustum fr = Frustum::fromViewProj(vp);
    float lodScale = std::clamp(glm::radians(50.f) / cam.fovY, 1.f, 12.f);  // telephoto: magnify → keep higher LODs further out
    lodScale *= opt.quality == 0 ? (extraLow_ ? .45f : .6f) : opt.quality == 1 ? .85f : 1.f;     // shorter LOD distances (trees, terrain) on the lower presets
    gatherView(kViewMain, fr, cam.pos, lodScale, false, -1);

    // Depth prepass, foliage is expensive to shade, cheap to reject.
    timers.prepass.begin();
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbDepthOnly.id);
    glViewport(0, 0, t.w, t.h);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    GLuint terrainQ = 0;
    if (diagAnimals) { glGenQueries(1, &terrainQ); glBeginQuery(GL_SAMPLES_PASSED, terrainQ); }
    static const char* dskip = std::getenv("WL_DIAG_SKIP");   // diagnosis only: grass, trees, terrain, animals
    auto skipDraw = [&](const char* what) { return dskip && std::strstr(dskip, what); };
    if (!skipDraw("terrain")) drawTerrain(vp, cam.pos, pTerrainDepth, lodScale, true, nullptr);
    if (terrainQ) { glEndQuery(GL_SAMPLES_PASSED); glGetQueryObjectuiv(terrainQ, GL_QUERY_RESULT, &diagTerrainSamples); glDeleteQueries(1, &terrainQ); }
    if (!skipDraw("trees")) drawInstanced(kViewMain, pMeshDepth, pImpDepth, false, false, nullptr, cam.pos);
    if (!skipDraw("animals")) drawAnimals(animals, pSkinDepth, nullptr, &fr, 0);
    if (!skipDraw("grass")) drawGrass(cam, pGrassDepth, opt.quality, false);
    timers.prepass.end();

    // SSAO
    timers.ssao.begin();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (opt.ssao) {
        glViewport(0, 0, t.ao.w, t.ao.h);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbAo.id);
        pSsao.use();
        pSsao.set("uNoiseOff", vec2(std::fmod(cam.frameIndex * 7.f, 64.f)));
        glBindTextureUnit(0, t.depth.id);
        gl::drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbAoBlur.id);
        pSsaoBlur.use();
        pSsaoBlur.set("uDir", vec2(2.f / t.w, 0.f));
        glBindTextureUnit(0, t.ao.id);
        glBindTextureUnit(1, t.depth.id);
        gl::drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbAo.id);
        pSsaoBlur.set("uDir", vec2(0.f, 2.f / t.h));
        glBindTextureUnit(0, t.aoBlur.id);
        gl::drawFullscreen();
        glBindTextureUnit(10, t.ao.id);
    } else {
        glBindTextureUnit(10, whiteTex.id);
    }
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    timers.ssao.end();

    // Opaque colour, shaded only where the prepass left the closest surface.
    timers.opaque.begin();
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbHdr.id);
    glViewport(0, 0, t.w, t.h);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
    if (!skipDraw("terrain")) drawTerrain(vp, cam.pos, pTerrain, lodScale, true, nullptr);
    if (!skipDraw("trees")) drawInstanced(kViewMain, pMesh, pImp, false, true, nullptr, cam.pos);
    if (!skipDraw("animals")) drawAnimals(animals, pSkin, nullptr, &fr, 1);
    if (!skipDraw("grass")) drawGrass(cam, pGrass, opt.quality, false);
    // Sky: where depth is still 0 (infinitely far).
    glDepthFunc(GL_GEQUAL);
    if (opt.quality > 0) drawFur(cam, animals, fr, t.h);
    glDisable(GL_CULL_FACE);
    pSky.use();
    gl::drawFullscreen();
    glEnable(GL_CULL_FACE);
    timers.opaque.end();

    // Water reads scene colour and depth.
    timers.water.begin();
    glBlitNamedFramebuffer(t.fbHdr.id, t.fbResolved.id, 0, 0, t.w, t.h, 0, 0, t.w, t.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDepthFunc(GL_GEQUAL);
    glDisable(GL_CULL_FACE);
    pWater.use();
    pWater.set("uRect", vec4(-world::kWorldSize * .5f, -world::kWorldSize * .5f, world::kWorldSize, world::kWorldSize));
    pWater.set("uWorldToUv", worldToUv_);
    glBindTextureUnit(0, reflColor.id);
    glBindTextureUnit(1, t.resolved.id);
    glBindTextureUnit(2, t.depth.id);
    glBindVertexArray(waterVao.id);
    // Only the region around the loch: the terrain rejects the rest by depth.
    glDrawElements(GL_TRIANGLES, waterIndexCount_, GL_UNSIGNED_INT, nullptr);
    stats.drawCalls++;
    if (opt.particles) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDisable(GL_DEPTH_TEST);
        gl::bindFullscreenVao();
        pParticles.use();
        pParticles.set("uBoxSize", env.rain > .05f ? 24.f : 18.f);
        pParticles.set("uRain", env.rain > .05f ? 1.f : 0.f);
        int n = env.rain > .05f ? 2600 : 340;
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, n);
        stats.drawCalls++;
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    timers.water.end();
}

void Renderer::requestDepthProbe(Targets& t, vec2 uv, float nearZ) {
    // A 5 x 5 pixel window: the median depth is the surface under the reticle, not one stray pixel (a blade of grass, a twig, the
    // edge of an antler). Depth is reversed-Z, so the median depth value is also the median distance.
    constexpr int kR = 2, kN = 2 * kR + 1;
    if (probeFence_) {
        GLenum s = glClientWaitSync(probeFence_, 0, 0);
        if (s == GL_ALREADY_SIGNALED || s == GL_CONDITION_SATISFIED) {
            float d[kN * kN] = {};
            glGetNamedBufferSubData(probePbo.id, 0, sizeof d, d);
            std::sort(d, d + kN * kN);
            const float m = d[kN * kN / 2];
            probeDist_ = m > 1e-7f ? probeNear_ / m : 1e6f;
            glDeleteSync(probeFence_);
            probeFence_ = nullptr;
        } else {
            return;
        }
    }
    probeNear_ = nearZ;
    int x = std::clamp(int(uv.x * t.w), kR, std::max(kR, t.w - 1 - kR)), y = std::clamp(int(uv.y * t.h), kR, std::max(kR, t.h - 1 - kR));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, t.fbDepthOnly.id);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, probePbo.id);
    glReadPixels(x - kR, y - kR, kN, kN, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    probeFence_ = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void Renderer::renderIdMask(const Camera& cam, const std::vector<AnimalDraw>& animals, bool testAgainstScene, const gl::Texture* sceneDepth) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbId.id);
    glViewport(0, 0, idMask.w, idMask.h);
    glClearColor(0, 0, 0, 0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    pIdSkin.use();
    glBindTextureUnit(1, sceneDepth ? sceneDepth->id : 0);
    pIdSkin.set("uDepthTest", testAgainstScene ? 1 : 0);
    pIdSkin.set("uBias", 0.003f);
    for (auto& a : animals) {
        if (!a.model) continue;
        glBindVertexArray(a.model->vao.id);
        pIdSkin.set("uModel", a.world);
        pIdSkin.set("uJointOffset", a.jointOffset);
        pIdSkin.set("uIdValue", float(a.id) / 255.f);
        for (auto& s : a.model->lods[1].subs)
            glDrawElements(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4));
    }
}

}  // namespace wl::render
