// CDLOD terrain: a quadtree of instanced grid patches, plus a low-resolution far mesh for the mountain ring.
#include <algorithm>
#include <functional>

#include <stb_image.h>

#include "core/log.hpp"
#include "rendering/renderer/renderer.hpp"

namespace wl::render {

using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;
using namespace world;

static constexpr int kPatchN = 32;

struct TerrainNode { vec4 offsetScale; vec4 morph; };

void Renderer::initTerrain() {
    const auto& T = world_->terrain;
    heightTex.create2D(GL_R32F, kGridN, kGridN);
    glTextureSubImage2D(heightTex.id, 0, 0, 0, kGridN, kGridN, GL_RED, GL_FLOAT, T.height.data());
    heightTex.params(GL_LINEAR, GL_LINEAR);
    maskTex.create2D(GL_RGBA8, kMaskN, kMaskN, 5);
    glTextureSubImage2D(maskTex.id, 0, 0, 0, kMaskN, kMaskN, GL_RGBA, GL_UNSIGNED_BYTE, T.mask.data());
    glGenerateTextureMipmap(maskTex.id);
    maskTex.params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
    farHeightTex.create2D(GL_R32F, kFarN, kFarN);
    glTextureSubImage2D(farHeightTex.id, 0, 0, 0, kFarN, kFarN, GL_RED, GL_FLOAT, T.farHeight.data());
    farHeightTex.params(GL_LINEAR, GL_LINEAR);
    worldToUv_ = vec4(1.f / kWorldSize, 1.f / kWorldSize, .5f, .5f);
    // Land-cover colour from Sentinel-2 (reflectance, shading removed), sRGB encoded.
    auto loadMacro = [&](const std::string& file, gl::Texture& tex) {
        int w, h, c;
        std::string path = assets_->root() + "/assets/realworld/" + file;
        uint8_t* d = stbi_load(path.c_str(), &w, &h, &c, 4);
        if (!d) { assets_->errors.push_back("Missing " + path); logError("Missing %s", path.c_str()); return; }
        int mips = 1 + int(std::floor(std::log2(float(std::max(w, h)))));
        tex.create2D(GL_SRGB8_ALPHA8, w, h, mips);
        glTextureSubImage2D(tex.id, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, d);
        glGenerateTextureMipmap(tex.id);
        tex.params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
        tex.anisotropy(8.f);
        stbi_image_free(d);
    };
    loadMacro("core_color.png", macroCore);
    loadMacro("far_color.png", macroFar);

    std::vector<std::string> names = {"withered_grass", "leafy_grass", "brown_mud_leaves_01", "rock_face_03", "dry_river_pebbles", "forest_floor", "rocks_ground_02", "mossy_rock"};
    std::vector<std::string> c, n, o;
    for (auto& s : names) { c.push_back("terrain_" + s + "_c"); n.push_back("terrain_" + s + "_n"); o.push_back("terrain_" + s + "_o"); }
    assets_->textureArray(c, layersC);
    assets_->textureArray(n, layersN);
    assets_->textureArray(o, layersO);

    auto makeGrid = [](int N, gl::Buffer& vb, gl::Buffer& ib, gl::VertexArray& vao, int& count) {
        std::vector<vec2> v;
        v.reserve(size_t(N + 1) * (N + 1));
        for (int y = 0; y <= N; y++)
            for (int x = 0; x <= N; x++) v.push_back(vec2(x, y) / float(N));
        std::vector<uint32_t> idx;
        idx.reserve(size_t(N) * N * 6);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                uint32_t a = y * (N + 1) + x, b = a + 1, c2 = a + N + 1, d = c2 + 1;
                // CCW seen from +Y.
                idx.insert(idx.end(), {a, c2, b, b, c2, d});
            }
        vb.create(v.size() * sizeof(vec2), v.data(), 0);
        ib.create(idx.size() * 4, idx.data(), 0);
        vao.create();
        glVertexArrayVertexBuffer(vao.id, 0, vb.id, 0, sizeof(vec2));
        glVertexArrayElementBuffer(vao.id, ib.id);
        glEnableVertexArrayAttrib(vao.id, 0);
        glVertexArrayAttribFormat(vao.id, 0, 2, GL_FLOAT, GL_FALSE, 0);
        glVertexArrayAttribBinding(vao.id, 0, 0);
        count = int(idx.size());
    };
    makeGrid(kPatchN, gridVbo, gridEbo, gridVao, gridIndexCount_);
    makeGrid(kFarMeshN, farGridVbo, farGridEbo, farGridVao, farIndexCount_);
    makeGrid(64, waterVbo, waterEbo, waterVao, waterIndexCount_);

    for (gl::Program* p : {&pTerrain, &pTerrainDepth, &pTerrainShadow, &pWater, &pGrass, &pGrassDepth}) p->set("uWorldToUv", worldToUv_);
    pTerrain.set("uCellSize", kCellSize);
    pTerrainDepth.set("uCellSize", kCellSize);
}

void Renderer::drawTerrain(const mat4& vp, const vec3& eye, gl::Program& prog, float lodScale, bool includeFar, const mat4* lightVP) {
    (void)lightVP;
    Frustum fr = Frustum::fromViewProj(vp);
    // Quadtree selection.
    std::vector<TerrainNode> nodes;
    nodes.reserve(256);
    const float leaf = 48.f;  // leaf patches give ~1.5 m vertices
    std::function<void(vec2, float)> visit = [&](vec2 org, float size) {
        float hMax = 900.f;
        vec3 center(org.x + size * .5f, hMax * .3f, org.y + size * .5f);
        float r = glm::length(vec3(size * .5f, hMax * .7f, size * .5f));
        if (!fr.sphere(center, r)) return;
        vec3 closest(std::clamp(eye.x, org.x, org.x + size), std::max(0.f, eye.y * .0f), std::clamp(eye.z, org.y, org.y + size));
        float d = glm::length(vec2(eye.x - closest.x, eye.z - closest.z));
        float range = size * 2.4f * lodScale;
        if (size > leaf && d < range) {
            float h = size * .5f;
            visit(org, h); visit(org + vec2(h, 0), h); visit(org + vec2(0, h), h); visit(org + vec2(h, h), h);
            return;
        }
        // Morph across the outer part of this patch's valid range so neighbouring LODs meet without cracks.
        float rng = size * 2.4f * 2.f * lodScale;
        nodes.push_back({vec4(org, size, float(kPatchN)), vec4(rng * .55f, rng * .95f, 0, 0)});
    };
    visit(vec2(-kWorldSize * .5f), kWorldSize);
    if ((nodeHead_ + nodes.size() + 1) * sizeof(TerrainNode) > nodeSsbo.region) nodeHead_ = 0;
    nodeSsbo.write(nodeHead_ * sizeof(TerrainNode), nodes.data(), nodes.size() * sizeof(TerrainNode));

    prog.use();
    prog.set("uNodeOffset", int(nodeHead_));
    prog.set("uWorldToUv", worldToUv_);
    prog.set("uHeightBias", 0.f);
    prog.set("uDiscardInside", 0.f);
    prog.set("uCellSize", kCellSize);
    glBindTextureUnit(4, heightTex.id);
    glBindTextureUnit(14, macroCore.id);
    glBindTextureUnit(0, layersC.id);
    glBindTextureUnit(1, layersN.id);
    glBindTextureUnit(2, layersO.id);
    glBindVertexArray(gridVao.id);
    glDrawElementsInstanced(GL_TRIANGLES, gridIndexCount_, GL_UNSIGNED_INT, nullptr, GLsizei(nodes.size()));
    stats.drawCalls++;
    stats.triangles += (long long)(nodes.size()) * gridIndexCount_ / 3;
    nodeHead_ += nodes.size();

    if (includeFar) {
        // One far node covering the ring. Sinks slightly under the core terrain's edge to hide the seam.
        TerrainNode farNode{vec4(-kFarSize * .5f, -kFarSize * .5f, kFarSize, float(kFarMeshN)), vec4(1e9f, 2e9f, 0, 0)};
        nodeSsbo.write(nodeHead_ * sizeof(TerrainNode), &farNode, sizeof farNode);
        prog.set("uNodeOffset", int(nodeHead_));
        prog.set("uWorldToUv", vec4(1.f / kFarSize, 1.f / kFarSize, .5f, .5f));
        prog.set("uHeightBias", -2.5f);
        prog.set("uDiscardInside", kWorldSize * .5f - 60.f);
        prog.set("uCellSize", kFarSize / (kFarN - 1));
        glBindTextureUnit(4, farHeightTex.id);
        glBindTextureUnit(14, macroFar.id);
        glBindVertexArray(farGridVao.id);
        glDrawElementsInstanced(GL_TRIANGLES, farIndexCount_, GL_UNSIGNED_INT, nullptr, 1);
        stats.drawCalls++;
        nodeHead_ += 1;
        glBindTextureUnit(4, heightTex.id);
        glBindTextureUnit(14, macroCore.id);
        prog.set("uWorldToUv", worldToUv_);
    }
}

}  // namespace wl::render
