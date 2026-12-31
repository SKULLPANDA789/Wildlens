// Binary formats shared by the cooker (tools/cook) and the runtime.
// Conventions: Y-up, right-handed, metres (same as glTF; no per-asset patching in gameplay code).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace wl::fmt {

inline constexpr uint32_t kModelMagic = 0x4D4C5757;   // "WWLM"
inline constexpr uint32_t kTexMagic = 0x544C5757;     // "WWLT"
inline constexpr uint32_t kModelVersion = 3;

// 36-byte vertex used for every mesh. For foliage, `weights` holds wind parameters
// (R = bend weight, G = flutter weight, B = branch phase) instead of skin weights.
#pragma pack(push, 1)
struct Vertex {
    float pos[3];
    uint32_t normal;   // GL_INT_2_10_10_10_REV
    uint32_t tangent;  // GL_INT_2_10_10_10_REV, w = bitangent sign
    float uv[2];
    uint8_t joints[4];
    uint8_t weights[4];
};
#pragma pack(pop)
static_assert(sizeof(Vertex) == 36);

inline uint32_t packSnorm1010102(glm::vec3 v, float w = 1.f) {
    auto q = [](float x) { return uint32_t(int(glm::clamp(x, -1.f, 1.f) * 511.f) & 0x3FF); };
    uint32_t a = w < 0 ? 3u : 1u;  // 2-bit snorm: 1 -> +1, 3 -> -1
    return q(v.x) | (q(v.y) << 10) | (q(v.z) << 20) | (a << 30);
}

enum MaterialFlags : uint32_t {
    kMatAlphaTest = 1,
    kMatTwoSided = 2,
    kMatFoliage = 4,  // wind + translucency
    kMatFur = 8,      // sheen lobe
};

struct Submesh {
    uint32_t firstIndex = 0, indexCount = 0, material = 0;
};
struct Lod {
    std::vector<Submesh> subs;
};
struct Material {
    std::string name, base, normal, orm;  // texture stems relative to assets/tex (empty = none)
    glm::vec4 baseFactor{1.f};
    float rough = 1.f, metal = 0.f;
    uint32_t flags = 0;
};
struct Joint {
    std::string name;
    int parent = -1;
    glm::mat4 inverseBind{1.f};
};
struct JointPose {
    glm::vec3 t{0.f};
    glm::quat r{1.f, 0.f, 0.f, 0.f};
    glm::vec3 s{1.f};
};
// Clips are baked at a uniform rate: frames[frame * jointCount + joint].
struct Clip {
    std::string name;
    float duration = 0.f;
    float fps = 30.f;
    uint32_t frameCount = 0;
    std::vector<JointPose> frames;
};
struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Lod> lods;
    std::vector<Material> materials;
    std::vector<Joint> joints;
    std::vector<JointPose> bindPose;
    std::vector<Clip> clips;
    glm::mat4 skeletonRoot{1.f};  // transform above the skeleton's root joints
    glm::vec3 boundsMin{0.f}, boundsMax{0.f};
};

// --- tiny binary serialisation -------------------------------------------------------------
struct Writer {
    FILE* f;
    template <class T> void pod(const T& v) { fwrite(&v, sizeof(T), 1, f); }
    template <class T> void vec(const std::vector<T>& v) {
        uint32_t n = uint32_t(v.size());
        pod(n);
        if (n) fwrite(v.data(), sizeof(T), n, f);
    }
    void str(const std::string& s) {
        uint32_t n = uint32_t(s.size());
        pod(n);
        if (n) fwrite(s.data(), 1, n, f);
    }
};
struct Reader {
    FILE* f;
    bool ok = true;
    template <class T> void pod(T& v) { ok = ok && fread(&v, sizeof(T), 1, f) == 1; }
    template <class T> void vec(std::vector<T>& v) {
        uint32_t n = 0;
        pod(n);
        if (!ok || n > (1u << 30)) { ok = false; return; }
        v.resize(n);
        if (n) ok = ok && fread(v.data(), sizeof(T), n, f) == n;
    }
    void str(std::string& s) {
        uint32_t n = 0;
        pod(n);
        if (!ok || n > (1u << 20)) { ok = false; return; }
        s.resize(n);
        if (n) ok = ok && fread(s.data(), 1, n, f) == n;
    }
};

template <class S> void serialiseModelStrings(S& s, Material& m) {
    s.str(m.name); s.str(m.base); s.str(m.normal); s.str(m.orm);
}

inline bool saveModel(const std::string& path, Model& m) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    Writer w{f};
    w.pod(kModelMagic); w.pod(kModelVersion);
    w.vec(m.vertices); w.vec(m.indices);
    w.pod(uint32_t(m.lods.size()));
    for (auto& l : m.lods) w.vec(l.subs);
    w.pod(uint32_t(m.materials.size()));
    for (auto& mt : m.materials) {
        w.str(mt.name); w.str(mt.base); w.str(mt.normal); w.str(mt.orm);
        w.pod(mt.baseFactor); w.pod(mt.rough); w.pod(mt.metal); w.pod(mt.flags);
    }
    w.pod(uint32_t(m.joints.size()));
    for (auto& j : m.joints) { w.str(j.name); w.pod(j.parent); w.pod(j.inverseBind); }
    w.vec(m.bindPose);
    w.pod(uint32_t(m.clips.size()));
    for (auto& c : m.clips) {
        w.str(c.name); w.pod(c.duration); w.pod(c.fps); w.pod(c.frameCount); w.vec(c.frames);
    }
    w.pod(m.skeletonRoot); w.pod(m.boundsMin); w.pod(m.boundsMax);
    fclose(f);
    return true;
}

inline bool loadModel(const std::string& path, Model& m, std::string* err = nullptr) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { if (err) *err = "cannot open " + path; return false; }
    Reader r{f};
    uint32_t magic = 0, ver = 0, n = 0;
    r.pod(magic); r.pod(ver);
    if (magic != kModelMagic || ver != kModelVersion) {
        if (err) *err = path + ": bad magic/version (re-run the cooker)";
        fclose(f);
        return false;
    }
    r.vec(m.vertices); r.vec(m.indices);
    r.pod(n); m.lods.resize(n);
    for (auto& l : m.lods) r.vec(l.subs);
    r.pod(n); m.materials.resize(n);
    for (auto& mt : m.materials) {
        r.str(mt.name); r.str(mt.base); r.str(mt.normal); r.str(mt.orm);
        r.pod(mt.baseFactor); r.pod(mt.rough); r.pod(mt.metal); r.pod(mt.flags);
    }
    r.pod(n); m.joints.resize(n);
    for (auto& j : m.joints) { r.str(j.name); r.pod(j.parent); r.pod(j.inverseBind); }
    r.vec(m.bindPose);
    r.pod(n); m.clips.resize(n);
    for (auto& c : m.clips) {
        r.str(c.name); r.pod(c.duration); r.pod(c.fps); r.pod(c.frameCount); r.vec(c.frames);
    }
    r.pod(m.skeletonRoot); r.pod(m.boundsMin); r.pod(m.boundsMax);
    fclose(f);
    if (!r.ok && err) *err = path + ": truncated file";
    return r.ok;
}

// Compressed texture container: one blob per mip, largest first.
struct TexHeader {
    uint32_t magic = kTexMagic;
    uint32_t width = 0, height = 0, mips = 0;
    uint32_t glInternalFormat = 0;
};

}  // namespace wl::fmt
