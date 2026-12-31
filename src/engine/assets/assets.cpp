#include "engine/assets/assets.hpp"

#include <cstdio>

#include "core/log.hpp"
#include "core/platform.hpp"

namespace wl::assets {

struct TexFile {
    fmt::TexHeader h;
    std::vector<std::vector<uint8_t>> mips;
};
static bool readTexFile(const std::string& path, TexFile& t) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    bool ok = fread(&t.h, sizeof t.h, 1, f) == 1 && t.h.magic == fmt::kTexMagic && t.h.mips > 0 && t.h.mips <= 16;
    if (ok) {
        t.mips.resize(t.h.mips);
        for (auto& m : t.mips) {
            uint32_t sz = 0;
            ok = ok && fread(&sz, 4, 1, f) == 1 && sz < (1u << 28);
            if (!ok) break;
            m.resize(sz);
            ok = fread(m.data(), 1, sz, f) == sz;
        }
    }
    fclose(f);
    return ok;
}

GLuint AssetCache::texture(const std::string& stem) {
    if (stem.empty()) return 0;
    auto it = textures_.find(stem);
    if (it != textures_.end()) return it->second.id;
    loadingPulse();
    std::string path = root_ + "/assets/tex/" + stem + ".wlt";
    TexFile t;
    if (!readTexFile(path, t)) {
        errors.push_back("Missing or corrupt texture " + path + " (run wl_cook)");
        logError("%s", errors.back().c_str());
        return 0;
    }
    gl::Texture tex;
    tex.create2D(t.h.glInternalFormat, t.h.width, t.h.height, t.h.mips);
    for (uint32_t m = 0; m < t.h.mips; m++)
        glCompressedTextureSubImage2D(tex.id, m, 0, 0, std::max(1u, t.h.width >> m), std::max(1u, t.h.height >> m), t.h.glInternalFormat, GLsizei(t.mips[m].size()), t.mips[m].data());
    tex.params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    tex.anisotropy(8.f);
    GLuint id = tex.id;
    textures_.emplace(stem, std::move(tex));
    return id;
}

bool AssetCache::textureArray(const std::vector<std::string>& stems, gl::Texture& out) {
    for (size_t i = 0; i < stems.size(); i++) {
        loadingPulse();
        TexFile t;
        std::string path = root_ + "/assets/tex/" + stems[i] + ".wlt";
        if (!readTexFile(path, t)) {
            errors.push_back("Missing texture layer " + path);
            logError("%s", errors.back().c_str());
            return false;
        }
        if (i == 0) out.create2DArray(t.h.glInternalFormat, t.h.width, t.h.height, int(stems.size()), t.h.mips);
        if (int(t.h.width) != out.w || int(t.h.mips) != out.mips) {
            errors.push_back("Texture layer size mismatch: " + path);
            return false;
        }
        for (uint32_t m = 0; m < t.h.mips; m++)
            glCompressedTextureSubImage3D(out.id, m, 0, 0, GLint(i), std::max(1u, t.h.width >> m), std::max(1u, t.h.height >> m), 1, t.h.glInternalFormat, GLsizei(t.mips[m].size()), t.mips[m].data());
    }
    out.params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    out.anisotropy(8.f);
    return true;
}

GpuModel* AssetCache::model(const std::string& name) {
    auto it = models_.find(name);
    if (it != models_.end()) return it->second.get();
    loadingPulse();
    fmt::Model m;
    std::string err;
    std::string path = root_ + "/assets/models/" + name + ".wlm";
    if (!fmt::loadModel(path, m, &err)) {
        errors.push_back(err);
        logError("model load failed: %s", err.c_str());
        return nullptr;
    }
    auto g = std::make_unique<GpuModel>();
    g->name = name;
    g->vbo.create(m.vertices.size() * sizeof(fmt::Vertex), m.vertices.data(), 0);
    g->ebo.create(m.indices.size() * 4, m.indices.data(), 0);
    modelBytes += g->vbo.size + g->ebo.size;
    g->vao.create();
    GLuint v = g->vao.id;
    glVertexArrayVertexBuffer(v, 0, g->vbo.id, 0, sizeof(fmt::Vertex));
    glVertexArrayElementBuffer(v, g->ebo.id);
    auto attrib = [&](GLuint i, GLint n, GLenum t, GLboolean norm, GLuint off) {
        glEnableVertexArrayAttrib(v, i);
        glVertexArrayAttribFormat(v, i, n, t, norm, off);
        glVertexArrayAttribBinding(v, i, 0);
    };
    attrib(0, 3, GL_FLOAT, GL_FALSE, 0);
    attrib(1, 4, GL_INT_2_10_10_10_REV, GL_TRUE, 12);
    attrib(2, 4, GL_INT_2_10_10_10_REV, GL_TRUE, 16);
    attrib(3, 2, GL_FLOAT, GL_FALSE, 20);
    // Joint indices are fetched as FLOATS (0..255, exact) and rounded back to integers in the vertex shader (mesh.vert).
    // The obvious integer attribute (glVertexArrayAttribIFormat) is mis-delivered by Intel UHD, driver 30.0.101.3111:
    // the shader saw joint indices above 255 (also when fetched as one 32-bit integer), which index outside the joint
    // buffer, collapse every skinned vertex to nothing, and made animals invisible at every distance (Sprint 2, S2-01).
    // The weight attribute below is a normalised byte attribute and is unaffected.
    attrib(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, 28);
    attrib(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, 32);
    g->lods = std::move(m.lods);
    for (auto& mt : m.materials) {
        GpuMaterial gm;
        gm.base = texture(mt.base);
        gm.normal = texture(mt.normal);
        gm.orm = texture(mt.orm);
        gm.baseFactor = mt.baseFactor;
        gm.rough = mt.rough; gm.metal = mt.metal; gm.flags = mt.flags;
        g->materials.push_back(gm);
    }
    g->boundsMin = m.boundsMin; g->boundsMax = m.boundsMax;
    g->joints = std::move(m.joints);
    g->bindPose = std::move(m.bindPose);
    g->clips = std::move(m.clips);
    g->skeletonRoot = m.skeletonRoot;
    GpuModel* out = g.get();
    models_.emplace(name, std::move(g));
    return out;
}

}  // namespace wl::assets
