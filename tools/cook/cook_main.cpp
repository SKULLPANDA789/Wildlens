// wl_cook: converts raw downloads in assets_src/ into runtime data in assets/.
//   - GLB/glTF -> .wlm (merged vertices, LODs via meshoptimizer, skeleton, baked 30 Hz clips)
//   - images   -> .wlt (BC1/BC3/BC5 with mips via stb_dxt)
//   - Poly Haven trees (millions of real needle triangles) -> simplified trunks + needle cards whose
//     atlas is rasterised from the scan's own needle geometry.
#define _CRT_SECURE_NO_WARNINGS
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_DXT_IMPLEMENTATION
#include <stb_dxt.h>
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>
#include <meshoptimizer.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <tuple>
#include <unordered_map>

#include "engine/assets/format.hpp"

namespace fs = std::filesystem;
using namespace wl;
using glm::vec2; using glm::vec3; using glm::vec4; using glm::mat4; using glm::quat;

static fs::path gSrc, gOut;

// Very large source scans (the 905 MB pine_tree_01.bin) can live outside the project folder, in an archive that mirrors the layout of
// assets_src/. The folder is named by the environment variable WL_ASSET_ARCHIVE or by the first non-comment line of
// assets_src/EXTERNAL_SOURCES.txt. A glTF stays in assets_src/; only buffers missing from there are read from the archive. Empty = none.
// tools/archive_source.ps1 verifies the archived files against assets_src/ARCHIVE_MANIFEST.csv (SHA-256).
static fs::path externalSourceRoot() {
    if (const char* e = std::getenv("WL_ASSET_ARCHIVE")) return fs::path(e);
    std::ifstream f(gSrc / "EXTERNAL_SOURCES.txt");
    for (std::string line; std::getline(f, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        if (!line.empty() && line[0] != '#') return fs::path(line);
    }
    return {};
}

// GL enums (no GL headers in the cooker).
constexpr uint32_t GL_BC1_SRGB = 0x8C4C, GL_BC1 = 0x83F0, GL_BC3_SRGB = 0x8C4F, GL_BC3 = 0x83F3, GL_BC5 = 0x8DBD;
enum class TexKind { ColorSrgb, ColorAlphaSrgb, Normal, Linear };

// ------------------------------------------------------------------------------- textures ---
static void parallelFor(int n, const std::function<void(int)>& fn) {
    int threads = std::max(1, int(std::thread::hardware_concurrency()) - 1);
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++)
        pool.emplace_back([&] {
            for (int i; (i = next++) < n;) fn(i);
        });
    for (auto& t : pool) t.join();
}

// Alpha-coverage preservation so needle cards do not thin out in the distance.
static float alphaCoverage(const uint8_t* rgba, int w, int h, float cutoff) {
    int c = 0;
    for (int i = 0; i < w * h; i++) c += rgba[i * 4 + 3] / 255.f > cutoff;
    return c / float(w * h);
}
static void scaleAlphaToCoverage(uint8_t* rgba, int w, int h, float target, float cutoff) {
    float lo = 0.1f, hi = 8.f;
    for (int it = 0; it < 12; it++) {
        float s = 0.5f * (lo + hi);
        int c = 0;
        for (int i = 0; i < w * h; i++) c += std::min(255.f, rgba[i * 4 + 3] * s) / 255.f > cutoff;
        if (c / float(w * h) < target) lo = s; else hi = s;
    }
    float s = 0.5f * (lo + hi);
    for (int i = 0; i < w * h; i++) rgba[i * 4 + 3] = uint8_t(std::min(255.f, rgba[i * 4 + 3] * s));
}

static bool writeTexture(const fs::path& out, std::vector<uint8_t> rgba, int w, int h, TexKind kind,
                         int maxSize = 2048, bool coverage = false) {
    if (std::max(w, h) > maxSize) {
        float s = float(maxSize) / std::max(w, h);
        int nw = std::max(4, int(w * s)), nh = std::max(4, int(h * s));
        std::vector<uint8_t> d(size_t(nw) * nh * 4);
        bool srgb = kind == TexKind::ColorSrgb || kind == TexKind::ColorAlphaSrgb;
        if (srgb) stbir_resize_uint8_srgb(rgba.data(), w, h, 0, d.data(), nw, nh, 0, STBIR_RGBA);
        else stbir_resize_uint8_linear(rgba.data(), w, h, 0, d.data(), nw, nh, 0, STBIR_RGBA);
        rgba.swap(d); w = nw; h = nh;
    }
    // Round down to multiple of 4 is not needed for BC when width/height are ≥4 and padded by edge repeat.
    fmt::TexHeader hdr;
    hdr.width = w; hdr.height = h;
    hdr.glInternalFormat = kind == TexKind::ColorSrgb ? GL_BC1_SRGB : kind == TexKind::ColorAlphaSrgb ? GL_BC3_SRGB
                           : kind == TexKind::Normal ? GL_BC5 : GL_BC1;
    int mips = 1 + int(std::floor(std::log2(std::max(w, h))));
    mips = std::max(1, mips - 2);  // stop at 4x4-ish; BC blocks below that waste nothing but are pointless
    hdr.mips = mips;
    fs::create_directories(out.parent_path());
    FILE* f = fopen(out.string().c_str(), "wb");
    if (!f) { std::cerr << "cannot write " << out << "\n"; return false; }
    fwrite(&hdr, sizeof(hdr), 1, f);
    const float cutoff = 0.45f;
    float cov = coverage ? alphaCoverage(rgba.data(), w, h, cutoff) : 0.f;
    int bytesPerBlock = (kind == TexKind::ColorSrgb || kind == TexKind::Linear) ? 8 : 16;
    std::vector<uint8_t> cur = rgba;
    int cw = w, ch = h;
    for (int m = 0; m < mips; m++) {
        int bw = (cw + 3) / 4, bh = (ch + 3) / 4;
        std::vector<uint8_t> blocks(size_t(bw) * bh * bytesPerBlock);
        for (int by = 0; by < bh; by++)
            for (int bx = 0; bx < bw; bx++) {
                uint8_t src[64];
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        int sx = std::min(bx * 4 + x, cw - 1), sy = std::min(by * 4 + y, ch - 1);
                        memcpy(src + (y * 4 + x) * 4, &cur[(size_t(sy) * cw + sx) * 4], 4);
                    }
                uint8_t* dst = &blocks[(size_t(by) * bw + bx) * bytesPerBlock];
                if (kind == TexKind::Normal) {
                    uint8_t rg[32];
                    for (int i = 0; i < 16; i++) { rg[i * 2] = src[i * 4]; rg[i * 2 + 1] = src[i * 4 + 1]; }
                    stb_compress_bc5_block(dst, rg);
                } else if (bytesPerBlock == 16) {
                    stb_compress_dxt_block(dst, src, 1, STB_DXT_HIGHQUAL);
                } else {
                    stb_compress_dxt_block(dst, src, 0, STB_DXT_HIGHQUAL);
                }
            }
        uint32_t sz = uint32_t(blocks.size());
        fwrite(&sz, 4, 1, f);
        fwrite(blocks.data(), 1, sz, f);
        if (m + 1 < mips) {
            int nw = std::max(1, cw / 2), nh = std::max(1, ch / 2);
            std::vector<uint8_t> d(size_t(nw) * nh * 4);
            bool srgb = kind == TexKind::ColorSrgb || kind == TexKind::ColorAlphaSrgb;
            if (srgb) stbir_resize_uint8_srgb(cur.data(), cw, ch, 0, d.data(), nw, nh, 0, STBIR_RGBA);
            else stbir_resize_uint8_linear(cur.data(), cw, ch, 0, d.data(), nw, nh, 0, STBIR_RGBA);
            cur.swap(d); cw = nw; ch = nh;
            if (coverage) scaleAlphaToCoverage(cur.data(), cw, ch, cov, cutoff);
        }
    }
    fclose(f);
    return true;
}

static bool cookImageFile(const fs::path& in, const std::string& stem, TexKind kind, int maxSize = 2048) {
    int w, h, c;
    uint8_t* d = stbi_load(in.string().c_str(), &w, &h, &c, 4);
    if (!d) { std::cerr << "cannot load " << in << "\n"; return false; }
    std::vector<uint8_t> v(d, d + size_t(w) * h * 4);
    stbi_image_free(d);
    return writeTexture(gOut / "tex" / (stem + ".wlt"), std::move(v), w, h, kind, maxSize);
}

// Load a glTF image (embedded or external) to RGBA8.
static bool loadGltfImage(const cgltf_image* img, const fs::path& base, std::vector<uint8_t>& out, int& w, int& h) {
    int c; uint8_t* d = nullptr;
    if (img->buffer_view) {
        auto* p = (const uint8_t*)img->buffer_view->buffer->data + img->buffer_view->offset;
        d = stbi_load_from_memory(p, int(img->buffer_view->size), &w, &h, &c, 4);
    } else if (img->uri) {
        std::string uri = img->uri;
        cgltf_decode_uri(uri.data());
        uri.resize(strlen(uri.c_str()));
        d = stbi_load((base / uri).string().c_str(), &w, &h, &c, 4);
    }
    if (!d) return false;
    out.assign(d, d + size_t(w) * h * 4);
    stbi_image_free(d);
    return true;
}

// ---------------------------------------------------------------------------- glTF helpers ---
static mat4 nodeLocal(const cgltf_node* n) {
    float m[16];
    cgltf_node_transform_local(n, m);
    return glm::make_mat4(m);
}
static mat4 nodeWorld(const cgltf_node* n) {
    float m[16];
    cgltf_node_transform_world(n, m);
    return glm::make_mat4(m);
}

struct RawVertex {
    vec3 pos, nor; vec4 tan; vec2 uv;
    uint8_t j[4]{}, w[4]{255, 0, 0, 0};
};

static std::vector<float> readAcc(const cgltf_accessor* a, int comps) {
    std::vector<float> v(a->count * comps);
    cgltf_accessor_unpack_floats(a, v.data(), v.size());
    return v;
}

static void appendPrimitive(const cgltf_primitive& prim, const mat4& xf, bool skinned, std::vector<RawVertex>& verts,
                            std::vector<uint32_t>& idx) {
    const cgltf_accessor *ap = nullptr, *an = nullptr, *at = nullptr, *auv = nullptr, *aj = nullptr, *aw = nullptr;
    for (size_t i = 0; i < prim.attributes_count; i++) {
        auto& at0 = prim.attributes[i];
        if (at0.type == cgltf_attribute_type_position) ap = at0.data;
        else if (at0.type == cgltf_attribute_type_normal) an = at0.data;
        else if (at0.type == cgltf_attribute_type_tangent) at = at0.data;
        else if (at0.type == cgltf_attribute_type_texcoord && at0.index == 0) auv = at0.data;
        else if (at0.type == cgltf_attribute_type_joints && at0.index == 0) aj = at0.data;
        else if (at0.type == cgltf_attribute_type_weights && at0.index == 0) aw = at0.data;
    }
    if (!ap) return;
    auto P = readAcc(ap, 3);
    std::vector<float> N, T, UV, W;
    if (an) N = readAcc(an, 3);
    if (at) T = readAcc(at, 4);
    if (auv) UV = readAcc(auv, 2);
    if (aw) W = readAcc(aw, 4);
    uint32_t base = uint32_t(verts.size());
    glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(xf)));
    verts.resize(base + ap->count);
    for (size_t i = 0; i < ap->count; i++) {
        RawVertex& v = verts[base + i];
        v.pos = vec3(xf * vec4(P[i * 3], P[i * 3 + 1], P[i * 3 + 2], 1));
        v.nor = an ? glm::normalize(nm * vec3(N[i * 3], N[i * 3 + 1], N[i * 3 + 2])) : vec3(0, 1, 0);
        v.tan = at ? vec4(glm::normalize(glm::mat3(xf) * vec3(T[i * 4], T[i * 4 + 1], T[i * 4 + 2])), T[i * 4 + 3]) : vec4(1, 0, 0, 1);
        v.uv = auv ? vec2(UV[i * 2], UV[i * 2 + 1]) : vec2(0);
        if (skinned && aj && aw) {
            cgltf_uint ji[4] = {};
            cgltf_accessor_read_uint(aj, i, ji, 4);
            float ws[4] = {W[i * 4], W[i * 4 + 1], W[i * 4 + 2], W[i * 4 + 3]};
            float tot = ws[0] + ws[1] + ws[2] + ws[3];
            if (tot <= 0) { ws[0] = 1; tot = 1; }
            // Quantise, then give any rounding error to the largest weight so that the bytes sum to exactly 255.
            int q[4], acc = 0, largest = 0;
            for (int k = 0; k < 4; k++) {
                v.j[k] = uint8_t(ji[k]);
                q[k] = int(ws[k] / tot * 255.f + .5f);
                acc += q[k];
                if (q[k] > q[largest]) largest = k;
            }
            q[largest] += 255 - acc;
            for (int k = 0; k < 4; k++) v.w[k] = uint8_t(glm::clamp(q[k], 0, 255));
        }
    }
    if (prim.indices) {
        size_t c = prim.indices->count, b = idx.size();
        idx.resize(b + c);
        cgltf_accessor_unpack_indices(prim.indices, &idx[b], sizeof(uint32_t), c);
        for (size_t i = b; i < b + c; i++) idx[i] += base;
    } else {
        for (uint32_t i = 0; i < ap->count; i++) idx.push_back(base + i);
    }
}

// Mikk-less tangents: derive from UV gradients when the asset lacks them.
static void computeTangentsIfMissing(std::vector<RawVertex>& v, const std::vector<uint32_t>& idx) {
    std::vector<vec3> t1(v.size(), vec3(0)), t2(v.size(), vec3(0));
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
        vec3 e1 = v[b].pos - v[a].pos, e2 = v[c].pos - v[a].pos;
        vec2 d1 = v[b].uv - v[a].uv, d2 = v[c].uv - v[a].uv;
        float det = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(det) < 1e-12f) continue;
        float r = 1.f / det;
        vec3 s = (e1 * d2.y - e2 * d1.y) * r, t = (e2 * d1.x - e1 * d2.x) * r;
        for (uint32_t k : {a, b, c}) { t1[k] += s; t2[k] += t; }
    }
    for (size_t i = 0; i < v.size(); i++) {
        vec3 n = v[i].nor, t = t1[i] - n * glm::dot(n, t1[i]);
        float l = glm::length(t);
        if (l < 1e-8f) {
            t = glm::abs(n.x) < .9f ? glm::cross(n, vec3(1, 0, 0)) : glm::cross(n, vec3(0, 1, 0));
            l = glm::length(t);
        }
        t /= l;
        v[i].tan = vec4(t, glm::dot(glm::cross(n, t), t2[i]) < 0 ? -1.f : 1.f);
    }
}

static fmt::Vertex toFinal(const RawVertex& r) {
    fmt::Vertex o;
    memcpy(o.pos, &r.pos, 12);
    o.normal = fmt::packSnorm1010102(r.nor);
    o.tangent = fmt::packSnorm1010102(vec3(r.tan), r.tan.w);
    o.uv[0] = r.uv.x; o.uv[1] = r.uv.y;
    memcpy(o.joints, r.j, 4); memcpy(o.weights, r.w, 4);
    return o;
}

static void cookMaterialTextures(const cgltf_data* d, const cgltf_material* m, const fs::path& base,
                                 const std::string& prefix, fmt::Material& out, int maxSize, int detailMax = 0) {   // detailMax: size cap for the normal and occlusion/roughness maps (0 = the same as maxSize)
    out.name = m->name ? m->name : "mat";
    auto stem = [&](const char* slot) { return prefix + "_" + out.name + "_" + slot; };
    auto cook = [&](const cgltf_texture* t, TexKind kind, const char* slot, std::string& dst, bool forceAOFromR = false) {
        if (!t || !t->image) return;
        std::vector<uint8_t> px; int w, h;
        if (!loadGltfImage(t->image, base, px, w, h)) { std::cerr << "  image load failed\n"; return; }
        if (forceAOFromR)
            for (size_t i = 0; i < size_t(w) * h; i++) px[i * 4] = 255;  // no AO map → R must be 1
        dst = stem(slot);
        const bool colour = kind == TexKind::ColorSrgb || kind == TexKind::ColorAlphaSrgb;
        writeTexture(gOut / "tex" / (dst + ".wlt"), std::move(px), w, h, kind, colour || detailMax <= 0 ? maxSize : detailMax);
    };
    auto& pbr = m->pbr_metallic_roughness;
    bool alpha = m->alpha_mode == cgltf_alpha_mode_mask || m->alpha_mode == cgltf_alpha_mode_blend;
    if (alpha) out.flags |= fmt::kMatAlphaTest;
    if (m->double_sided) out.flags |= fmt::kMatTwoSided;
    cook(pbr.base_color_texture.texture, alpha ? TexKind::ColorAlphaSrgb : TexKind::ColorSrgb, "c", out.base);
    cook(m->normal_texture.texture, TexKind::Normal, "n", out.normal);
    bool sameAo = m->occlusion_texture.texture && m->occlusion_texture.texture == pbr.metallic_roughness_texture.texture;
    cook(pbr.metallic_roughness_texture.texture, TexKind::Linear, "o", out.orm, !sameAo);
    out.baseFactor = glm::make_vec4(pbr.base_color_factor);
    out.rough = pbr.roughness_factor;
    out.metal = pbr.metallic_factor;
    (void)d;
}

// Greedy LODs per submesh; all LODs share the vertex buffer.
static void buildLods(fmt::Model& model, const std::vector<RawVertex>& verts, const std::vector<std::vector<uint32_t>>& perMat,
                      const std::vector<float>& lodRatios) {
    for (float ratio : lodRatios) {
        fmt::Lod lod;
        for (size_t mi = 0; mi < perMat.size(); mi++) {
            const auto& src = perMat[mi];
            if (src.empty()) continue;
            std::vector<uint32_t> out = src;
            if (ratio < 1.f) {
                size_t target = size_t(src.size() * ratio) / 3 * 3;
                float err = 0;
                size_t n = meshopt_simplify(out.data(), src.data(), src.size(), &verts[0].pos.x, verts.size(),
                                            sizeof(RawVertex), target, 0.03f, meshopt_SimplifyLockBorder, &err);
                out.resize(n);
            }
            meshopt_optimizeVertexCache(out.data(), out.data(), out.size(), verts.size());
            fmt::Submesh s;
            s.firstIndex = uint32_t(model.indices.size());
            s.indexCount = uint32_t(out.size());
            s.material = uint32_t(mi);
            model.indices.insert(model.indices.end(), out.begin(), out.end());
            lod.subs.push_back(s);
        }
        model.lods.push_back(std::move(lod));
    }
}

static void finishBounds(fmt::Model& m) {
    vec3 lo(1e9f), hi(-1e9f);
    for (auto& v : m.vertices) {
        vec3 p = glm::make_vec3(v.pos);
        lo = glm::min(lo, p); hi = glm::max(hi, p);
    }
    m.boundsMin = lo; m.boundsMax = hi;
}

// PN-triangle subdivision (Vlachos et al. 2001): each edge midpoint is lifted onto a cubic patch from the vertex normals.
// The source animals have about 4k triangles, so antlers, ears and silhouettes are faceted at telephoto magnification.
// This rounds the shape without inventing detail. Normals are averaged by position so hard edges and UV seams never crack.
static void pnSubdivide(std::vector<RawVertex>& v, std::vector<uint32_t>& idx) {
    struct Key { int64_t x, y, z; bool operator<(const Key& o) const { return std::tie(x, y, z) < std::tie(o.x, o.y, o.z); } };
    auto keyOf = [](vec3 p) { return Key{int64_t(std::llround(p.x * 20000.f)), int64_t(std::llround(p.y * 20000.f)), int64_t(std::llround(p.z * 20000.f))}; };
    std::map<Key, vec3> sum;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        vec3 a = v[idx[i]].pos, b = v[idx[i + 1]].pos, c = v[idx[i + 2]].pos;
        vec3 fn = glm::cross(b - a, c - a);  // area weighted
        for (int k = 0; k < 3; k++) sum[keyOf(v[idx[i + k]].pos)] += fn;
    }
    std::vector<vec3> smooth(v.size());
    for (size_t i = 0; i < v.size(); i++) {
        auto it = sum.find(keyOf(v[i].pos));
        vec3 n = it != sum.end() ? it->second : v[i].nor;
        float l = glm::length(n);
        smooth[i] = l > 1e-9f ? n / l : v[i].nor;
        v[i].nor = smooth[i];
    }
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> mids;
    auto midOf = [&](uint32_t a, uint32_t b) -> uint32_t {
        auto key = std::minmax(a, b);
        auto it = mids.find({key.first, key.second});
        if (it != mids.end()) return it->second;
        // Order by position, so that duplicate seam vertices compute an identical point.
        const RawVertex& A0 = v[a]; const RawVertex& B0 = v[b];
        bool swap = keyOf(B0.pos) < keyOf(A0.pos);
        vec3 P1 = swap ? B0.pos : A0.pos, P2 = swap ? A0.pos : B0.pos;
        vec3 N1 = swap ? smooth[b] : smooth[a], N2 = swap ? smooth[a] : smooth[b];
        vec3 b210 = (2.f * P1 + P2 - glm::dot(P2 - P1, N1) * N1) / 3.f;
        vec3 b120 = (2.f * P2 + P1 - glm::dot(P1 - P2, N2) * N2) / 3.f;
        RawVertex m;
        m.pos = (P1 + 3.f * b210 + 3.f * b120 + P2) / 8.f;
        m.nor = glm::normalize(smooth[a] + smooth[b]);
        vec3 t = vec3(A0.tan) + vec3(B0.tan);
        m.tan = vec4(glm::length(t) > 1e-6f ? glm::normalize(t) : vec3(A0.tan), A0.tan.w);
        m.uv = (A0.uv + B0.uv) * .5f;
        // Average the skinning, keep the four strongest influences, and make the bytes total exactly 255.
        std::map<int, int> w;
        for (int k = 0; k < 4; k++) { w[A0.j[k]] += A0.w[k]; w[B0.j[k]] += B0.w[k]; }
        std::vector<std::pair<int, int>> sorted;
        for (auto& [j, wt] : w) if (wt > 0) sorted.push_back({wt, j});
        std::sort(sorted.rbegin(), sorted.rend());
        int tot = 0, n = std::min<int>(4, int(sorted.size()));
        for (int k = 0; k < n; k++) tot += sorted[k].first;
        int acc = 0;
        for (int k = 0; k < 4; k++) {
            if (k < n) { m.j[k] = uint8_t(sorted[k].second); m.w[k] = uint8_t(k + 1 == n ? 255 - acc : sorted[k].first * 255 / tot); acc += m.w[k]; }
            else { m.j[k] = 0; m.w[k] = 0; }
        }
        uint32_t id = uint32_t(v.size());
        v.push_back(m);
        smooth.push_back(m.nor);
        mids[{key.first, key.second}] = id;
        return id;
    };
    std::vector<uint32_t> out;
    out.reserve(idx.size() * 4);
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
        uint32_t ab = midOf(a, b), bc = midOf(b, c), ca = midOf(c, a);
        for (uint32_t x : {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca}) out.push_back(x);
    }
    idx.swap(out);
}

// -------------------------------------------------------------------- skinned / static models ---
// Optional extras for models that do not come from the Terra set: a smaller size for the detail maps, material flags the source should
// not carry, and the animation clips renamed to the names the game looks up (an empty new name drops the clip).
struct CookOptions {
    int detailTexSize = 0;
    uint32_t clearFlags = 0;
    std::vector<std::pair<std::string, std::string>> clipRename;
};
static bool cookModel(const fs::path& in, const std::string& name, std::vector<float> lodRatios, uint32_t extraFlags, int texSize, int subdivLevels = 0, const CookOptions* co = nullptr) {
    cgltf_options opt{};
    cgltf_data* d = nullptr;
    if (cgltf_parse_file(&opt, in.string().c_str(), &d) != cgltf_result_success) { std::cerr << "parse failed " << in << "\n"; return false; }
    if (cgltf_load_buffers(&opt, d, in.string().c_str()) != cgltf_result_success) { std::cerr << "buffers failed " << in << "\n"; cgltf_free(d); return false; }
    fmt::Model model;
    std::vector<RawVertex> verts;
    std::vector<std::vector<uint32_t>> perMat(std::max<size_t>(1, d->materials_count));
    const cgltf_skin* skin = d->skins_count ? &d->skins[0] : nullptr;
    bool hadTangents = false;
    for (size_t ni = 0; ni < d->nodes_count; ni++) {
        const cgltf_node* n = &d->nodes[ni];
        if (!n->mesh) continue;
        bool skinned = n->skin != nullptr;
        mat4 xf = skinned ? mat4(1.f) : nodeWorld(n);
        for (size_t pi = 0; pi < n->mesh->primitives_count; pi++) {
            auto& prim = n->mesh->primitives[pi];
            std::vector<uint32_t> idx;
            appendPrimitive(prim, xf, skinned, verts, idx);
            for (size_t a = 0; a < prim.attributes_count; a++) hadTangents |= prim.attributes[a].type == cgltf_attribute_type_tangent;
            size_t mi = prim.material ? size_t(prim.material - d->materials) : 0;
            perMat[mi].insert(perMat[mi].end(), idx.begin(), idx.end());
        }
    }
    std::vector<uint32_t> allIdx;
    for (auto& p : perMat) allIdx.insert(allIdx.end(), p.begin(), p.end());
    if (!hadTangents) computeTangentsIfMissing(verts, allIdx);

    model.materials.resize(perMat.size());
    fs::path base = in.parent_path();
    for (size_t i = 0; i < d->materials_count; i++) {
        cookMaterialTextures(d, &d->materials[i], base, name, model.materials[i], texSize, co ? co->detailTexSize : 0);
        model.materials[i].flags |= extraFlags;
        if (co) model.materials[i].flags &= ~co->clearFlags;
    }
    if (!d->materials_count) model.materials[0].name = "default";
    if (subdivLevels > 0) {
        // LOD0 is the smoothed mesh, LOD1 keeps the original triangles, later LODs simplify those.
        std::vector<std::vector<uint32_t>> baseMat = perMat;
        for (auto& p : perMat)
            for (int l = 0; l < subdivLevels; l++) pnSubdivide(verts, p);
        std::vector<float> first{1.f};
        buildLods(model, verts, perMat, first);
        buildLods(model, verts, baseMat, lodRatios);
    } else {
        buildLods(model, verts, perMat, lodRatios);
    }
    model.vertices.reserve(verts.size());
    for (auto& v : verts) model.vertices.push_back(toFinal(v));

    if (skin) {
        std::unordered_map<const cgltf_node*, int> jointIdx;
        for (size_t i = 0; i < skin->joints_count; i++) jointIdx[skin->joints[i]] = int(i);
        model.joints.resize(skin->joints_count);
        model.bindPose.resize(skin->joints_count);
        std::vector<float> ibm;
        if (skin->inverse_bind_matrices) ibm = readAcc(skin->inverse_bind_matrices, 16);
        const cgltf_node* rootParent = nullptr;
        for (size_t i = 0; i < skin->joints_count; i++) {
            auto* jn = skin->joints[i];
            auto& j = model.joints[i];
            j.name = jn->name ? jn->name : "";
            auto it = jn->parent ? jointIdx.find(jn->parent) : jointIdx.end();
            j.parent = it != jointIdx.end() ? it->second : -1;
            if (j.parent < 0) rootParent = jn->parent;
            if (!ibm.empty()) j.inverseBind = glm::make_mat4(&ibm[i * 16]);
            fmt::JointPose bp;
            if (jn->has_translation) bp.t = glm::make_vec3(jn->translation);
            if (jn->has_rotation) bp.r = quat(jn->rotation[3], jn->rotation[0], jn->rotation[1], jn->rotation[2]);
            if (jn->has_scale) bp.s = glm::make_vec3(jn->scale);
            model.bindPose[i] = bp;
        }
        if (rootParent) model.skeletonRoot = nodeWorld(rootParent);
        // Bake clips. Parents always precede children is NOT guaranteed by glTF, so runtime sorts; here we keep order.
        for (size_t ai = 0; ai < d->animations_count; ai++) {
            auto& a = d->animations[ai];
            fmt::Clip clip;
            clip.name = a.name ? a.name : "clip";
            if (co) {
                bool drop = false;
                for (const auto& r : co->clipRename) if (r.first == clip.name) { clip.name = r.second; drop = r.second.empty(); }
                if (drop) continue;
            }
            float dur = 0;
            for (size_t s = 0; s < a.samplers_count; s++) dur = std::max(dur, a.samplers[s].input->max[0]);
            if (dur <= 0) continue;
            clip.duration = dur;
            clip.fps = 30.f;
            clip.frameCount = std::max(2u, uint32_t(std::ceil(dur * clip.fps)) + 1);
            clip.frames.assign(clip.frameCount * model.joints.size(), {});
            for (uint32_t f = 0; f < clip.frameCount; f++)
                for (size_t j = 0; j < model.joints.size(); j++) clip.frames[f * model.joints.size() + j] = model.bindPose[j];
            for (size_t c = 0; c < a.channels_count; c++) {
                auto& ch = a.channels[c];
                auto it = jointIdx.find(ch.target_node);
                if (it == jointIdx.end()) continue;
                int comps = ch.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
                if (ch.target_path != cgltf_animation_path_type_rotation && ch.target_path != cgltf_animation_path_type_translation &&
                    ch.target_path != cgltf_animation_path_type_scale) continue;
                auto times = readAcc(ch.sampler->input, 1);
                auto vals = readAcc(ch.sampler->output, comps);
                bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
                int stride = cubic ? comps * 3 : comps, off = cubic ? comps : 0;
                for (uint32_t f = 0; f < clip.frameCount; f++) {
                    float t = std::min(dur, f / clip.fps);
                    size_t k = std::upper_bound(times.begin(), times.end(), t) - times.begin();
                    size_t k1 = std::min(k, times.size() - 1), k0 = k ? k - 1 : 0;
                    float a01 = (k0 == k1 || ch.sampler->interpolation == cgltf_interpolation_type_step) ? 0.f
                                : (t - times[k0]) / std::max(1e-6f, times[k1] - times[k0]);
                    auto& pose = clip.frames[f * model.joints.size() + it->second];
                    const float* v0 = &vals[k0 * stride + off];
                    const float* v1 = &vals[k1 * stride + off];
                    if (comps == 4) {
                        quat q0(v0[3], v0[0], v0[1], v0[2]), q1(v1[3], v1[0], v1[1], v1[2]);
                        pose.r = glm::normalize(glm::slerp(q0, q1, a01));
                    } else {
                        vec3 r = glm::mix(glm::make_vec3(v0), glm::make_vec3(v1), a01);
                        if (ch.target_path == cgltf_animation_path_type_translation) pose.t = r; else pose.s = r;
                    }
                }
            }
            model.clips.push_back(std::move(clip));
        }
    }
    finishBounds(model);
    fs::create_directories(gOut / "models");
    bool ok = fmt::saveModel((gOut / "models" / (name + ".wlm")).string(), model);
    size_t tris = 0;
    for (auto& s : model.lods[0].subs) tris += s.indexCount / 3;
    std::cout << "  " << name << ": lod0 tris=" << tris << " verts=" << model.vertices.size() << " joints=" << model.joints.size()
              << " clips=" << model.clips.size() << " bounds=(" << model.boundsMax.x - model.boundsMin.x << "," << model.boundsMax.y - model.boundsMin.y
              << "," << model.boundsMax.z - model.boundsMin.z << ")\n";
    cgltf_free(d);
    return ok;
}

// ---------------------------------------------------------------------------- tree cooking ---
// The Poly Haven pines model every needle. We keep trunk/branch meshes (simplified) and replace needles by
// oriented cards. The card atlas is rasterised on the CPU from the scan's own needle triangles and textures.
struct Image { int w = 0, h = 0; std::vector<uint8_t> px; };
static vec4 sampleImg(const Image& im, vec2 uv) {
    uv = glm::fract(uv);
    int x = std::min(int(uv.x * im.w), im.w - 1), y = std::min(int(uv.y * im.h), im.h - 1);
    const uint8_t* p = &im.px[(size_t(y) * im.w + x) * 4];
    return vec4(p[0], p[1], p[2], p[3]) / 255.f;
}

struct NeedleTri { vec3 p[3]; vec2 uv[3]; };
struct Tile { std::vector<uint8_t> color, normal; };

static inline float edge(vec2 a, vec2 b, vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

// Orthographic raster of a spray of needles into one atlas tile. `extent` is half the tile's world size.
static Tile rasterTile(const std::vector<NeedleTri>& tris, vec3 c, vec3 u, vec3 v, vec3 n, float extent, int size, const Image& diff) {
    const int ss = 2, S = size * ss;
    std::vector<float> depth(size_t(S) * S, -1e9f);
    std::vector<vec3> col(size_t(S) * S, vec3(0)), nor(size_t(S) * S, vec3(0, 0, 1));
    std::vector<uint8_t> cov(size_t(S) * S, 0);
    auto toPx = [&](vec3 p) { return vec2((glm::dot(p - c, u) / extent * .5f + .5f) * S, (glm::dot(p - c, v) / extent * .5f + .5f) * S); };
    for (auto& t : tris) {
        vec2 a = toPx(t.p[0]), b = toPx(t.p[1]), cc = toPx(t.p[2]);
        float area = edge(a, b, cc);
        if (std::abs(area) < 1e-4f) continue;
        vec3 fn = glm::normalize(glm::cross(t.p[1] - t.p[0], t.p[2] - t.p[0]));
        vec3 ln(glm::dot(fn, u), glm::dot(fn, v), glm::dot(fn, n));
        if (ln.z < 0) ln = -ln;
        // Needles are thinner than a texel at tile res; expand the triangle a little so sprays remain solid.
        int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, cc.x}))) - 1), x1 = std::min(S - 1, int(std::ceil(std::max({a.x, b.x, cc.x}))) + 1);
        int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, cc.y}))) - 1), y1 = std::min(S - 1, int(std::ceil(std::max({a.y, b.y, cc.y}))) + 1);
        float da = glm::dot(t.p[0] - c, n), db = glm::dot(t.p[1] - c, n), dc = glm::dot(t.p[2] - c, n);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                vec2 p(x + .5f, y + .5f);
                float w0 = edge(b, cc, p) / area, w1 = edge(cc, a, p) / area, w2 = 1.f - w0 - w1;
                const float slack = 0.9f / std::max(1.f, std::sqrt(std::abs(area)));
                if (w0 < -slack || w1 < -slack || w2 < -slack) continue;
                float z = w0 * da + w1 * db + w2 * dc;
                size_t i = size_t(y) * S + x;
                if (z < depth[i]) continue;
                depth[i] = z;
                vec2 uv = w0 * t.uv[0] + w1 * t.uv[1] + w2 * t.uv[2];
                col[i] = vec3(sampleImg(diff, vec2(uv.x, uv.y)));
                nor[i] = ln;
                cov[i] = 255;
            }
    }
    Tile out;
    out.color.resize(size_t(size) * size * 4);
    out.normal.resize(size_t(size) * size * 4);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            vec3 cs(0), ns(0); int a = 0;
            for (int j = 0; j < ss; j++)
                for (int i = 0; i < ss; i++) {
                    size_t k = size_t(y * ss + j) * S + (x * ss + i);
                    if (cov[k]) { cs += col[k]; ns += nor[k]; a++; }
                }
            uint8_t* cp = &out.color[(size_t(y) * size + x) * 4];
            uint8_t* np = &out.normal[(size_t(y) * size + x) * 4];
            if (a) { cs /= float(a); ns = glm::normalize(ns); } else { ns = vec3(0, 0, 1); }
            for (int k = 0; k < 3; k++) cp[k] = uint8_t(glm::clamp(cs[k], 0.f, 1.f) * 255.f);
            cp[3] = uint8_t(a * 255 / (ss * ss));
            np[0] = uint8_t(ns.x * 127.5f + 127.5f); np[1] = uint8_t(ns.y * 127.5f + 127.5f); np[2] = 255; np[3] = 255;
        }
    return out;
}

// Spread opaque colours into transparent texels so mips do not pull in black fringes.
static void dilate(std::vector<uint8_t>& rgba, int w, int h, int iterations) {
    for (int it = 0; it < iterations; it++) {
        auto src = rgba;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                size_t i = (size_t(y) * w + x) * 4;
                if (src[i + 3] > 0) continue;
                int r = 0, g = 0, b = 0, c = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                        size_t j = (size_t(ny) * w + nx) * 4;
                        if (src[j + 3] == 0 && src[j] == 0 && src[j + 1] == 0 && src[j + 2] == 0) continue;
                        r += src[j]; g += src[j + 1]; b += src[j + 2]; c++;
                    }
                if (c) { rgba[i] = uint8_t(r / c); rgba[i + 1] = uint8_t(g / c); rgba[i + 2] = uint8_t(b / c); }
            }
    }
}

struct Basis { vec3 c, u, v, n; float halfU, halfV; };

static Basis fitCard(const std::vector<vec3>& pts, vec3 crownCenter, std::mt19937& rng) {
    vec3 mean(0);
    for (auto& p : pts) mean += p;
    mean /= float(pts.size());
    double cxx = 0, cxy = 0, cxz = 0, cyy = 0, cyz = 0, czz = 0;
    for (auto& p : pts) {
        vec3 d = p - mean;
        cxx += d.x * d.x; cxy += d.x * d.y; cxz += d.x * d.z; cyy += d.y * d.y; cyz += d.y * d.z; czz += d.z * d.z;
    }
    glm::mat3 C{float(cxx), float(cxy), float(cxz), float(cxy), float(cyy), float(cyz), float(cxz), float(cyz), float(czz)};
    // Principal direction by power iteration (longest axis of the spray).
    vec3 e1 = glm::normalize(vec3(.6f, .3f, .7f));
    for (int i = 0; i < 16; i++) { vec3 x = C * e1; float l = glm::length(x); if (l < 1e-9f) break; e1 = x / l; }
    // Card plane: contains the spray's long axis, normal biased toward "outward+up" from the crown centre.
    vec3 outward = glm::normalize(mean - crownCenter + vec3(0, .6f, 0));
    vec3 e2 = glm::cross(outward, e1);
    if (glm::length(e2) < 1e-4f) e2 = glm::cross(vec3(0, 1, 0), e1);
    e2 = glm::normalize(e2);
    vec3 n = glm::normalize(glm::cross(e1, e2));
    std::uniform_real_distribution<float> jit(-.25f, .25f);
    n = glm::normalize(n + e1 * jit(rng) + e2 * jit(rng));
    e2 = glm::normalize(glm::cross(n, e1));
    std::vector<float> ud, vd;
    ud.reserve(pts.size()); vd.reserve(pts.size());
    for (auto& p : pts) { ud.push_back(std::abs(glm::dot(p - mean, e1))); vd.push_back(std::abs(glm::dot(p - mean, e2))); }
    size_t q = size_t(pts.size() * .93);
    std::nth_element(ud.begin(), ud.begin() + q, ud.end());
    std::nth_element(vd.begin(), vd.begin() + q, vd.end());
    return {mean, e1, e2, n, ud[q], vd[q]};
}

static uint64_t voxelKey(vec3 p, float size) {
    auto q = [&](float x) { return uint64_t(int64_t(std::floor(x / size)) + (1 << 20)); };
    return q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
}

// Cards for one tree at a given voxel size. Each card samples a random atlas tile; vertex normals blend the card
// normal with the crown-sphere normal, the standard trick that gives billboarded foliage soft volumetric shading.
static void emitCards(const std::vector<NeedleTri>& needles, float voxel, float scale, float sphereBlend, vec3 crownCenter, float crownR,
                      vec3 treeBase, int atlasDim, std::vector<RawVertex>& verts, std::vector<uint32_t>& idx, std::mt19937& rng) {
    std::unordered_map<uint64_t, std::vector<vec3>> cells;
    for (size_t i = 0; i < needles.size(); i += 4) {
        vec3 c = (needles[i].p[0] + needles[i].p[1] + needles[i].p[2]) / 3.f;
        cells[voxelKey(c, voxel)].push_back(c);
    }
    std::uniform_int_distribution<int> tile(0, atlasDim * atlasDim - 1);
    std::uniform_real_distribution<float> phase(0.f, 1.f);
    for (auto& [k, pts] : cells) {
        if (pts.size() < 6) continue;
        Basis b = fitCard(pts, crownCenter, rng);
        float hu = std::max(b.halfU, voxel * .35f) * scale, hv = std::max(b.halfV, voxel * .28f) * scale;
        hu = std::min(hu, voxel * 1.7f); hv = std::min(hv, voxel * 1.4f);
        int t = tile(rng);
        vec2 uvMin(float(t % atlasDim) / atlasDim, float(t / atlasDim) / atlasDim);
        float uvS = 1.f / atlasDim;
        vec3 sphereN = glm::normalize(b.c - crownCenter + vec3(0, crownR * .25f, 0));
        uint8_t ph = uint8_t(phase(rng) * 255.f);
        // Bend weight grows with height & distance from trunk: drives coherent tree-level wind in the shader.
        float dist = glm::length(vec2(b.c.x - treeBase.x, b.c.z - treeBase.z));
        uint8_t bend = uint8_t(glm::clamp(dist / 5.f, .1f, 1.f) * 255.f);
        auto quad = [&](vec3 ax, vec3 ay, vec3 nrm) {
            uint32_t base = uint32_t(verts.size());
            vec3 n = glm::normalize(glm::mix(nrm, sphereN, sphereBlend));
            for (int i = 0; i < 4; i++) {
                float sx = (i == 1 || i == 2) ? 1.f : -1.f, sy = i >= 2 ? 1.f : -1.f;
                RawVertex v;
                v.pos = b.c + ax * sx + ay * sy;
                v.nor = n;
                v.tan = vec4(glm::normalize(ax), 1.f);
                v.uv = uvMin + vec2((sx * .5f + .5f), (sy * .5f + .5f)) * uvS;
                v.w[0] = bend; v.w[1] = 255; v.w[2] = ph; v.w[3] = 0;
                verts.push_back(v);
            }
            for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(base + i);
        };
        quad(b.u * hu, b.v * hv, b.n);
        if (pts.size() > 60) quad(b.u * hu * .85f, b.n * hv * .8f, glm::normalize(glm::cross(b.u, b.n)));  // crossed card for dense sprays
    }
}

static bool cookTree(const std::string& name, float voxelNear, float voxelFar, int triTrunk, int tileSize) {
    fs::path in = gSrc / "trees" / name / (name + ".gltf");
    if (!fs::exists(in)) { std::cerr << "missing " << in << "\n"; return false; }
    std::cout << "tree " << name << ": parsing...\n";
    cgltf_options opt{};
    cgltf_data* d = nullptr;
    if (cgltf_parse_file(&opt, in.string().c_str(), &d) != cgltf_result_success) return false;
    // Buffers are normally next to the glTF. If one is missing there, look in the external archive (same relative layout).
    fs::path bufferBase = in;
    for (size_t bi = 0; bi < d->buffers_count; bi++) {
        const char* uri = d->buffers[bi].uri;
        if (!uri || std::strncmp(uri, "data:", 5) == 0 || fs::exists(in.parent_path() / uri)) continue;
        fs::path ext = externalSourceRoot();
        fs::path alt = ext / "trees" / name / (name + ".gltf");
        if (!ext.empty() && fs::exists(alt.parent_path() / uri)) {
            bufferBase = alt;
            std::cout << "tree " << name << ": buffer " << uri << " is not in " << in.parent_path().string() << ", reading it from the archive " << alt.parent_path().string() << "\n";
        } else {
            std::cerr << "tree " << name << ": buffer " << uri << " is missing from " << in.parent_path().string()
                      << (ext.empty() ? " and no archive is configured (WL_ASSET_ARCHIVE, assets_src/EXTERNAL_SOURCES.txt)\n" : " and from the archive " + ext.string() + "\n");
            cgltf_free(d);
            return false;
        }
    }
    if (cgltf_load_buffers(&opt, d, bufferBase.string().c_str()) != cgltf_result_success) { cgltf_free(d); return false; }
    fs::path base = in.parent_path();

    // Twig diffuse for the atlas.
    Image twig;
    for (size_t i = 0; i < d->materials_count; i++) {
        std::string mn = d->materials[i].name ? d->materials[i].name : "";
        if (mn.find("twig") != std::string::npos && d->materials[i].pbr_metallic_roughness.base_color_texture.texture)
            loadGltfImage(d->materials[i].pbr_metallic_roughness.base_color_texture.texture->image, base, twig.px, twig.w, twig.h);
    }
    if (twig.px.empty()) { std::cerr << "no twig texture\n"; cgltf_free(d); return false; }

    std::mt19937 rng(1234);
    const int atlasDim = 4;
    bool atlasDone = false;
    int variant = 0;
    for (size_t ni = 0; ni < d->nodes_count; ni++) {
        const cgltf_node* n = &d->nodes[ni];
        if (!n->mesh) continue;
        std::vector<RawVertex> solidVerts;
        std::map<std::string, std::vector<uint32_t>> solidByMat;
        std::vector<NeedleTri> needles;
        std::map<std::string, const cgltf_material*> matPtr;
        // Node translation just lays the variants out in a row: drop it so each tree is rooted at the origin.
        mat4 xf = nodeWorld(n);
        xf[3] = vec4(0, 0, 0, 1);
        for (size_t pi = 0; pi < n->mesh->primitives_count; pi++) {
            auto& prim = n->mesh->primitives[pi];
            std::string mn = prim.material && prim.material->name ? prim.material->name : "mat";
            if (mn.find("twig") != std::string::npos) {
                std::vector<RawVertex> v; std::vector<uint32_t> ix;
                appendPrimitive(prim, xf, false, v, ix);
                size_t stride = std::max<size_t>(1, ix.size() / 3 / 700000);  // cap at 700k needle tris for speed
                needles.reserve(ix.size() / 3 / stride + 1);
                for (size_t t = 0; t + 2 < ix.size(); t += 3 * stride) {
                    NeedleTri nt;
                    for (int k = 0; k < 3; k++) { nt.p[k] = v[ix[t + k]].pos; nt.uv[k] = v[ix[t + k]].uv; }
                    needles.push_back(nt);
                }
            } else {
                std::vector<uint32_t> ix;
                appendPrimitive(prim, xf, false, solidVerts, ix);
                auto& dst = solidByMat[mn];
                dst.insert(dst.end(), ix.begin(), ix.end());
                matPtr[mn] = prim.material;
            }
        }
        if (needles.empty()) continue;
        vec3 lo(1e9f), hi(-1e9f);
        for (auto& t : needles) { lo = glm::min(lo, t.p[0]); hi = glm::max(hi, t.p[0]); }
        vec3 crownCenter = (lo + hi) * .5f;
        float crownR = glm::length(hi - lo) * .5f;

        // --- atlas (once per species, from the first variant's densest sprays)
        if (!atlasDone) {
            std::cout << "  rasterising needle atlas...\n";
            float cell = voxelNear;
            std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
            for (uint32_t i = 0; i < needles.size(); i++) cells[voxelKey((needles[i].p[0] + needles[i].p[1] + needles[i].p[2]) / 3.f, cell)].push_back(i);
            std::vector<std::vector<uint32_t>*> ordered;
            for (auto& [k, v] : cells) ordered.push_back(&v);
            std::sort(ordered.begin(), ordered.end(), [](auto* a, auto* b) { return a->size() > b->size(); });
            int A = atlasDim * tileSize;
            std::vector<uint8_t> cAtlas(size_t(A) * A * 4, 0), nAtlas(size_t(A) * A * 4, 0);
            size_t step = std::max<size_t>(1, std::min<size_t>(ordered.size() / 2, 200) / (atlasDim * atlasDim));
            std::mutex mu;
            parallelFor(atlasDim * atlasDim, [&](int ti) {
                auto& ids = *ordered[std::min(ordered.size() - 1, ti * step)];
                std::vector<vec3> pts; std::vector<NeedleTri> local;
                for (auto id : ids) { local.push_back(needles[id]); pts.push_back((needles[id].p[0] + needles[id].p[1] + needles[id].p[2]) / 3.f); }
                std::mt19937 r(ti + 77);
                Basis b = fitCard(pts, crownCenter, r);
                float ext = std::max(b.halfU, b.halfV) * 1.05f;
                Tile t = rasterTile(local, b.c, b.u, b.v, b.n, ext, tileSize, twig);
                int ox = (ti % atlasDim) * tileSize, oy = (ti / atlasDim) * tileSize;
                std::lock_guard lk(mu);
                for (int y = 0; y < tileSize; y++) {
                    memcpy(&cAtlas[(size_t(y + oy) * A + ox) * 4], &t.color[size_t(y) * tileSize * 4], size_t(tileSize) * 4);
                    memcpy(&nAtlas[(size_t(y + oy) * A + ox) * 4], &t.normal[size_t(y) * tileSize * 4], size_t(tileSize) * 4);
                }
            });
            dilate(cAtlas, A, A, 8);
            writeTexture(gOut / "tex" / (name + "_needles_c.wlt"), cAtlas, A, A, TexKind::ColorAlphaSrgb, A, true);
            writeTexture(gOut / "tex" / (name + "_needles_n.wlt"), nAtlas, A, A, TexKind::Normal, A);
            atlasDone = true;
        }

        // --- geometry
        fmt::Model model;
        std::vector<RawVertex> verts = solidVerts;
        computeTangentsIfMissing(verts, [&] { std::vector<uint32_t> a; for (auto& [k, v] : solidByMat) a.insert(a.end(), v.begin(), v.end()); return a; }());
        for (auto& v : verts) {
            // Woody parts sway far less than needle sprays and share the tree-level bend only.
            float dist = glm::length(vec2(v.pos.x, v.pos.z));
            v.w[0] = uint8_t(glm::clamp(dist / 5.f, 0.f, .6f) * 255.f); v.w[1] = 0; v.w[2] = 0; v.w[3] = 0;
        }
        std::vector<fmt::Material> mats;
        std::vector<std::vector<uint32_t>> perMat;
        for (auto& [mn, ix] : solidByMat) {
            fmt::Material m;
            if (const cgltf_material* cm = matPtr[mn]) cookMaterialTextures(d, cm, base, name, m, 1024);
            m.flags &= ~(fmt::kMatAlphaTest);
            mats.push_back(m);
            perMat.push_back(ix);
        }
        fmt::Material needleMat;
        needleMat.name = "needles";
        needleMat.base = name + "_needles_c";
        needleMat.normal = name + "_needles_n";
        needleMat.flags = fmt::kMatAlphaTest | fmt::kMatTwoSided | fmt::kMatFoliage;
        needleMat.rough = .62f;
        mats.push_back(needleMat);
        uint32_t needleIdx = uint32_t(mats.size() - 1);

        // Solid LODs (fractions chosen to hit a triangle budget).
        size_t solidTris = 0;
        for (auto& p : perMat) solidTris += p.size() / 3;
        float r0 = std::min(1.f, float(triTrunk) / std::max<size_t>(1, solidTris));
        float r1 = r0 * .22f;
        model.materials = mats;
        // Each LOD: simplified solid + cards.
        for (int lod = 0; lod < 2; lod++) {
            fmt::Lod l;
            float ratio = lod == 0 ? r0 : r1;
            for (size_t mi = 0; mi < perMat.size(); mi++) {
                std::vector<uint32_t> out(perMat[mi].size());
                size_t target = size_t(perMat[mi].size() * ratio) / 3 * 3;
                float err = 0;
                size_t c = meshopt_simplify(out.data(), perMat[mi].data(), perMat[mi].size(), &solidVerts[0].pos.x, solidVerts.size(), sizeof(RawVertex),
                                            target, lod == 0 ? .05f : .4f, 0, &err);
                out.resize(c);
                fmt::Submesh s{uint32_t(model.indices.size()), uint32_t(c), uint32_t(mi)};
                model.indices.insert(model.indices.end(), out.begin(), out.end());
                l.subs.push_back(s);
            }
            std::vector<uint32_t> cardIdx;
            emitCards(needles, lod == 0 ? voxelNear : voxelFar, lod == 0 ? 1.45f : 1.25f, lod == 0 ? .55f : .8f, crownCenter, crownR, vec3(0), atlasDim, verts, cardIdx, rng);
            fmt::Submesh s{uint32_t(model.indices.size()), uint32_t(cardIdx.size()), needleIdx};
            model.indices.insert(model.indices.end(), cardIdx.begin(), cardIdx.end());
            l.subs.push_back(s);
            model.lods.push_back(std::move(l));
        }
        // Compact: most raw trunk vertices are unused after simplification.
        std::vector<uint32_t> remap(verts.size());
        size_t uniq = meshopt_optimizeVertexFetchRemap(remap.data(), model.indices.data(), model.indices.size(), verts.size());
        std::vector<RawVertex> compact(uniq);
        meshopt_remapVertexBuffer(compact.data(), verts.data(), verts.size(), sizeof(RawVertex), remap.data());
        meshopt_remapIndexBuffer(model.indices.data(), model.indices.data(), model.indices.size(), remap.data());
        model.vertices.reserve(compact.size());
        for (auto& v : compact) model.vertices.push_back(toFinal(v));
        finishBounds(model);
        std::string outName = name + "_" + char('a' + variant);
        fs::create_directories(gOut / "models");
        fmt::saveModel((gOut / "models" / (outName + ".wlm")).string(), model);
        size_t t0 = 0, t1 = 0;
        for (auto& s : model.lods[0].subs) t0 += s.indexCount / 3;
        for (auto& s : model.lods[1].subs) t1 += s.indexCount / 3;
        std::cout << "  " << outName << ": lod0=" << t0 << " tris, lod1=" << t1 << " tris, verts=" << model.vertices.size() << " height="
                  << model.boundsMax.y - model.boundsMin.y << " width=" << model.boundsMax.x - model.boundsMin.x << "\n";
        variant++;
    }
    cgltf_free(d);
    return variant > 0;
}

// ------------------------------------------------------------------ safari wildlife (authored in code) ---
#include "safari_models.inl"

// ---------------------------------------------------------------------------------- main -----
int main(int argc, char** argv) {
    gSrc = argc > 1 ? argv[1] : "assets_src";
    gOut = argc > 2 ? argv[2] : "assets";
    std::string what = argc > 3 ? argv[3] : "all";
    bool ok = true;
    auto want = [&](const char* s) { return what == "all" || what == s; };

    if (want("animals")) {
        std::cout << "animals\n";
        for (const char* c : {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Fox", "MountainHare", "Heron", "Mallard", "Ptarmigan"}) {
            fs::path p = gSrc / "animals" / (std::string(c) + ".glb");
            if (fs::exists(p)) ok &= cookModel(p, c, {1.f, .45f}, fmt::kMatFur, 1024, 2);
            else { std::cerr << "missing " << p << "\n"; ok = false; }
        }
    }
    // The elephant is a cooked glTF: "Rigged African Elephant Bull" by AnimalAnimator.com, CC BY 4.0 (assets_src/animals/sources/). A 107-joint
    // anatomical rig, five clips built from published studies of elephant locomotion, an 8K colour map and 4K normal and roughness maps.
    // It is already 78,000 triangles, so no subdivision; three levels of detail; the colour map at 4096 and the detail maps at 2048; the source's
    // two-sided flag is dropped (the body is a closed surface); the clips are renamed to the names the game looks up. "Attack" is not used.
    if (want("elephant")) {
        std::cout << "elephant\n";
        fs::path p = gSrc / "animals" / "AfricanElephantBull.glb";
        if (fs::exists(p)) {
            CookOptions o;
            o.detailTexSize = 2048;
            o.clearFlags = fmt::kMatTwoSided;
            o.clipRename = {{"01_Idle", "Idle"}, {"02_Walk", "Walk"}, {"03_Run", "Run"}, {"04_Eating", "Eat"}, {"05_Attack", ""}};
            ok &= cookModel(p, "Elephant", {1.f, .35f, .12f}, 0, 4096, 0, &o);
        } else { std::cerr << "missing " << p << "\n"; ok = false; }
    }
    // The zebra is generated, not converted: no source file is read (tools/cook/safari_models.inl). `wl_cook assets_src assets safari Zebra` builds it alone.
    if (want("safari")) {
        std::cout << "safari wildlife (the zebra, from the museum photograph)\n";
        ok &= safari::cookSafari(argc > 4 ? argv[4] : "");
    }
    if (want("nature")) {
        std::cout << "nature\n";
        for (const char* c : {"boulder_1", "stump", "mossy_rock_a_1", "mossy_rock_a_2", "mossy_rock_a_3", "mossy_rock_b_1", "mossy_rock_b_2", "mossy_rock_b_3"}) {
            fs::path p = gSrc / "nature" / (std::string(c) + ".glb");
            if (fs::exists(p)) ok &= cookModel(p, c, {1.f, .4f}, 0, 1024);
            else { std::cerr << "missing " << p << "\n"; ok = false; }
        }
        fs::path fern = gSrc / "nature" / "fern.glb";
        if (fs::exists(fern)) ok &= cookModel(fern, "fern", {1.f, .4f}, fmt::kMatAlphaTest | fmt::kMatTwoSided | fmt::kMatFoliage, 1024);
    }
    if (want("terrain")) {
        std::cout << "terrain layers\n";
        const char* layers[] = {"withered_grass", "leafy_grass", "brown_mud_leaves_01", "rock_face_03", "dry_river_pebbles", "forest_floor", "rocks_ground_02", "mossy_rock"};
        parallelFor(8 * 3, [&](int i) {
            const char* t = layers[i / 3];
            const char* files[] = {"diff.jpg", "nor.jpg", "arm.jpg"};
            const char* suffix[] = {"c", "n", "o"};
            TexKind kinds[] = {TexKind::ColorSrgb, TexKind::Normal, TexKind::Linear};
            int s = i % 3;
            cookImageFile(gSrc / "terrain" / t / files[s], std::string("terrain_") + t + "_" + suffix[s], kinds[s], s == 2 ? 1024 : 2048);
        });
    }
    if (want("trees")) {
        ok &= cookTree("pine_tree_01", .34f, .8f, 5000, 512);
        ok &= cookTree("pine_sapling_small", .09f, .2f, 400, 256);
        ok &= cookTree("fir_sapling", .09f, .2f, 400, 256);
    }
    std::cout << (ok ? "COOK OK\n" : "COOK HAD ERRORS\n");
    return ok ? 0 : 1;
}
