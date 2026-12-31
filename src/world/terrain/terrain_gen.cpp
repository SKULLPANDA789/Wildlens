#include "environment/terrain/terrain_gen.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <glm/gtc/type_ptr.hpp>
#include <thread>

#include "core/log.hpp"
#include <stb_image.h>
#include "engine/rng_scatter.hpp"

namespace wl::world {
namespace {

using glm::vec2; using glm::vec3;

// Value-gradient noise, deterministic and platform-stable.
inline float hash2(int x, int y, int s) {
    uint32_t h = uint32_t(x) * 0x8DA6B343u ^ uint32_t(y) * 0xD8163841u ^ uint32_t(s) * 0xCB1AB31Fu;
    h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15;
    return float(h & 0xFFFFFF) / 16777215.f;
}
inline float grad(int x, int y, int s, float dx, float dy) {
    float a = hash2(x, y, s) * 6.2831853f;
    return std::cos(a) * dx + std::sin(a) * dy;
}
float gnoise(float x, float y, int s) {
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float a = grad(ix, iy, s, fx, fy), b = grad(ix + 1, iy, s, fx - 1, fy), c = grad(ix, iy + 1, s, fx, fy - 1), d = grad(ix + 1, iy + 1, s, fx - 1, fy - 1);
    return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 1.5f;
}
float fbm(vec2 p, int oct, int s, float gain = .5f) {
    float a = 1, f = 0, n = 0;
    for (int i = 0; i < oct; i++) {
        f += a * gnoise(p.x, p.y, s + i);
        n += a; a *= gain;
        p = vec2(p.x * 1.6f - p.y * 1.2f, p.x * 1.2f + p.y * 1.6f) * 1.0f + vec2(13.1f, 7.7f);
    }
    return f / n;
}
float ridged(vec2 p, int oct, int s) {
    float a = 1, f = 0, n = 0, w = 1;
    for (int i = 0; i < oct; i++) {
        float r = 1.f - std::abs(gnoise(p.x, p.y, s + i));
        r *= r;
        f += a * r * w;
        n += a;
        w = std::clamp(r * 1.6f, 0.f, 1.f);
        a *= .5f;
        p = vec2(p.x * 1.6f - p.y * 1.2f, p.x * 1.2f + p.y * 1.6f) + vec2(3.3f, 9.1f);
    }
    return f / n;
}
inline float sstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

// Droplet hydraulic erosion (Mei/Beyer style), carves the gullies that make hillsides believable at distance.
struct Eroder {
    std::vector<float>& h;
    int n;
    float cell;
    float sample(float x, float y, float* gx = nullptr, float* gy = nullptr) const {
        int ix = std::clamp(int(x), 0, n - 2), iy = std::clamp(int(y), 0, n - 2);
        float fx = x - ix, fy = y - iy;
        const float* r0 = &h[size_t(iy) * n + ix];
        float a = r0[0], b = r0[1], c = r0[n], d = r0[n + 1];
        if (gx) *gx = (b - a) * (1 - fy) + (d - c) * fy;
        if (gy) *gy = (c - a) * (1 - fx) + (d - b) * fx;
        return a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy;
    }
    void droplets(int count, uint64_t seed) {
        Pcg32 rng(seed);
        for (int k = 0; k < count; k++) {
            float x = rng.range(2.f, n - 3.f), y = rng.range(2.f, n - 3.f);
            float dx = 0, dy = 0, vel = 1, water = 1, sediment = 0;
            for (int life = 0; life < 48; life++) {
                float gx, gy;
                float h0 = sample(x, y, &gx, &gy);
                const float inertia = .25f;
                dx = dx * inertia - gx * (1 - inertia);
                dy = dy * inertia - gy * (1 - inertia);
                float len = std::sqrt(dx * dx + dy * dy);
                if (len < 1e-5f) break;
                dx /= len; dy /= len;
                float nx = x + dx, ny = y + dy;
                if (nx < 2 || ny < 2 || nx >= n - 3 || ny >= n - 3) break;
                float h1 = sample(nx, ny);
                float dh = h1 - h0;
                float cap = std::max(-dh, .01f) * vel * water * 4.f;
                int ix = int(x), iy = int(y);
                float fx = x - ix, fy = y - iy;
                auto deposit = [&](float amt) {
                    float* r = &h[size_t(iy) * n + ix];
                    r[0] += amt * (1 - fx) * (1 - fy); r[1] += amt * fx * (1 - fy);
                    r[n] += amt * (1 - fx) * fy; r[n + 1] += amt * fx * fy;
                };
                if (sediment > cap || dh > 0) {
                    float amt = dh > 0 ? std::min(dh, sediment) : (sediment - cap) * .3f;
                    sediment -= amt;
                    deposit(amt);
                } else {
                    float amt = std::min((cap - sediment) * .3f, -dh);
                    // Erode over a small radius, avoids narrow pits at 1.5 m grid.
                    for (int oy = -1; oy <= 1; oy++)
                        for (int ox = -1; ox <= 1; ox++) {
                            float w = (ox == 0 && oy == 0) ? .36f : (ox == 0 || oy == 0) ? .11f : .05f;
                            h[size_t(iy + oy) * n + ix + ox] -= amt * w;
                        }
                    sediment += amt;
                }
                vel = std::sqrt(std::max(0.f, vel * vel - dh * 4.f));
                water *= .985f;
                x = nx; y = ny;
            }
        }
    }
};

void parallelRows(int n, const std::function<void(int)>& fn) {
    int T = std::max(2u, std::thread::hardware_concurrency());
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < T; t++)
        pool.emplace_back([&] { for (int i; (i = next++) < n;) fn(i); });
    for (auto& t : pool) t.join();
}

}  // namespace

glm::vec2 lochCenter() { return {-250.f, 820.f}; }   // western basin of Loch Beinn a' Mheadhoin
glm::vec2 startPoint() { return {-1152.f, 768.f}; }  // open ground west of the loch

float TerrainData::heightAt(float x, float z) const {
    float fx = std::clamp((x + kWorldSize * .5f) / kCellSize, 0.f, float(kGridN) - 1.001f);
    float fz = std::clamp((z + kWorldSize * .5f) / kCellSize, 0.f, float(kGridN) - 1.001f);
    int ix = int(fx), iz = int(fz);
    fx -= ix; fz -= iz;
    const float* r = &height[size_t(iz) * kGridN + ix];
    return (r[0] * (1 - fx) + r[1] * fx) * (1 - fz) + (r[kGridN] * (1 - fx) + r[kGridN + 1] * fx) * fz;
}
glm::vec3 TerrainData::normalAt(float x, float z) const {
    const float e = kCellSize;
    return glm::normalize(glm::vec3(heightAt(x - e, z) - heightAt(x + e, z), 2 * e, heightAt(x, z - e) - heightAt(x, z + e)));
}
float TerrainData::slopeAt(float x, float z) const { return 1.f - normalAt(x, z).y; }
glm::vec4 TerrainData::maskAt(float x, float z) const {
    float fx = std::clamp((x + kWorldSize * .5f) / kWorldSize, 0.f, 1.f) * (kMaskN - 1);
    float fz = std::clamp((z + kWorldSize * .5f) / kWorldSize, 0.f, 1.f) * (kMaskN - 1);
    int ix = int(fx + .5f), iz = int(fz + .5f);
    const uint8_t* m = &mask[(size_t(iz) * kMaskN + ix) * 4];
    return glm::vec4(m[0], m[1], m[2], m[3]) / 255.f;
}

namespace {
// Catmull-Rom on a square float grid; the DEM is 30 m, upsampled twice before it reaches us.
float bicubic(const std::vector<float>& g, int n, float u, float v) {
    float fx = glm::clamp(u, 0.f, 1.f) * (n - 1), fz = glm::clamp(v, 0.f, 1.f) * (n - 1);
    int ix = int(fx), iz = int(fz);
    float tx = fx - ix, tz = fz - iz;
    auto w = [](float t, float* c) {
        float t2 = t * t, t3 = t2 * t;
        c[0] = -.5f * t3 + t2 - .5f * t; c[1] = 1.5f * t3 - 2.5f * t2 + 1.f; c[2] = -1.5f * t3 + 2.f * t2 + .5f * t; c[3] = .5f * t3 - .5f * t2;
    };
    float cx[4], cz[4];
    w(tx, cx); w(tz, cz);
    float s = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            int X = std::clamp(ix - 1 + i, 0, n - 1), Z = std::clamp(iz - 1 + j, 0, n - 1);
            s += g[size_t(Z) * n + X] * cx[i] * cz[j];
        }
    return s;
}
bool readRaw(const std::string& path, std::vector<float>& out, size_t count) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { logError("Missing real-world data: %s (run tools/realworld/build_realworld.py)", path.c_str()); return false; }
    out.resize(count);
    bool ok = fread(out.data(), 4, count, f) == count;
    fclose(f);
    if (!ok) logError("Truncated real-world data: %s", path.c_str());
    return ok;
}
constexpr int kSrcN = 1025;
}  // namespace

static void buildMask(TerrainData& t, const std::vector<float>& sd, const uint8_t* cover) {
    t.mask.resize(size_t(kMaskN) * kMaskN * 4);
    parallelRows(kMaskN, [&](int z) {
        for (int x = 0; x < kMaskN; x++) {
            float u = float(x) / (kMaskN - 1), v = float(z) / (kMaskN - 1);
            vec2 p = (vec2(u, v) - .5f) * kWorldSize;
            float h = t.heightAt(p.x, p.y), slope = t.slopeAt(p.x, p.y);
            float fx = u * (kSrcN - 1), fz = v * (kSrcN - 1);
            int ix = std::min(int(fx), kSrcN - 2), iz = std::min(int(fz), kSrcN - 2);
            float ax = fx - ix, az = fz - iz;
            auto cov = [&](int c) {
                const uint8_t* m = cover;
                auto at = [&](int X, int Z) { return float(m[(size_t(Z) * kSrcN + X) * 3 + c]); };
                return ((at(ix, iz) * (1 - ax) + at(ix + 1, iz) * ax) * (1 - az) + (at(ix, iz + 1) * (1 - ax) + at(ix + 1, iz + 1) * ax) * az) / 255.f;
            };
            // Real cover, with fine noise so that stand edges break up below the satellite's 10 m pixels.
            float edge = gnoise(p.x * .06f, p.y * .06f, 61) * .22f + gnoise(p.x * .17f, p.y * .17f, 62) * .1f;
            float forest = sstep(.3f, .62f, cov(0) + edge) * (1.f - sstep(.24f, .42f, slope));
            forest *= sstep(70.f, 200.f, glm::length(p - startPoint()));
            float heather = sstep(.18f, .62f, cov(1) + edge) * (1.f - sstep(.25f, .45f, slope));
            float wet = sstep(.1f, .42f, fbm(p * .009f, 3, 71)) * (1.f - sstep(2.f, 40.f, h)) * (1.f - sstep(.04f, .16f, slope));
            float d = bicubic(sd, kSrcN, u, v) + fbm(p * .03f, 3, 91) * 5.f;
            float shore = 1.f - sstep(0.f, 24.f, -d);
            uint8_t* o = &t.mask[(size_t(z) * kMaskN + x) * 4];
            o[0] = uint8_t(std::clamp(forest, 0.f, 1.f) * 255);
            o[1] = uint8_t(std::clamp(heather, 0.f, 1.f) * 255);
            o[2] = uint8_t(std::clamp(wet, 0.f, 1.f) * 255);
            o[3] = uint8_t(std::clamp(shore, 0.f, 1.f) * 255);
        }
    });
}

bool generateTerrain(TerrainData& out, const std::string& cachePath, const std::string& rw, uint64_t seed) {
    out.seed = seed;
    out.height.resize(size_t(kGridN) * kGridN);
    out.farHeight.resize(size_t(kFarN) * kFarN);
    std::vector<float> src, sd;
    if (!readRaw(rw + "/core_height.f32", src, size_t(kSrcN) * kSrcN)) return false;
    if (!readRaw(rw + "/core_water_sd.f32", sd, size_t(kSrcN) * kSrcN)) return false;
    if (!readRaw(rw + "/far_height.f32", out.farHeight, size_t(kFarN) * kFarN)) return false;
    int mw, mh, mc;
    uint8_t* cover = stbi_load((rw + "/core_mask.png").c_str(), &mw, &mh, &mc, 3);
    if (!cover || mw != kSrcN || mh != kSrcN) { logError("Missing or wrong-size core_mask.png in %s", rw.c_str()); if (cover) stbi_image_free(cover); return false; }

    bool loaded = false;
    const uint32_t version = 14;
    if (FILE* f = fopen(cachePath.c_str(), "rb")) {
        uint64_t s = 0; uint32_t v = 0;
        loaded = fread(&s, 8, 1, f) == 1 && fread(&v, 4, 1, f) == 1 && s == seed && v == version;
        loaded = loaded && fread(out.height.data(), 4, out.height.size(), f) == out.height.size();
        fclose(f);
    }
    if (!loaded) {
        logInfo("Building terrain from Copernicus DEM (first run only)...");
        auto waterDistance = [&](vec2 p, float u, float v) { return bicubic(sd, kSrcN, u, v) + fbm(p * .03f, 3, 91) * 5.f; };
        auto shoreline = [&](float land, float d) {
            // Inside the loch: a shelving bed. Just outside: a gentle bank rising into the real terrain.
            if (d > 0.f) return -std::min(d * .055f + d * d * .0009f + .02f, 16.f);
            float t = sstep(0.f, 34.f, -d);
            return glm::mix(.04f + -d * .05f, land, t);
        };
        parallelRows(kGridN, [&](int z) {
            for (int x = 0; x < kGridN; x++) {
                float u = float(x) / (kGridN - 1), v = float(z) / (kGridN - 1);
                vec2 p = (vec2(u, v) - .5f) * kWorldSize;
                float h = bicubic(src, kSrcN, u, v);
                // Slope from the DEM selects how rough the added sub-30 m relief should be.
                float e = 8.f / kWorldSize;
                float dx = (bicubic(src, kSrcN, u + e, v) - bicubic(src, kSrcN, u - e, v)) / 16.f, dz = (bicubic(src, kSrcN, u, v + e) - bicubic(src, kSrcN, u, v - e)) / 16.f;
                float s = std::min(1.f, std::sqrt(dx * dx + dz * dz) * 1.6f);
                h += fbm(p * .018f, 4, 23) * (1.1f + 2.6f * s);
                h += fbm(p * .07f, 3, 29) * (.28f + .5f * s);
                h += fbm(p * .27f, 2, 31) * .13f;
                h += (ridged(p * .022f, 3, 37) - .35f) * s * s * 5.f;   // rock ribs on the steep faces
                float edge = std::max(std::abs(p.x), std::abs(p.y)) - (kWorldSize * .5f - 180.f);
                if (edge > 0.f) {
                    float fu = (p.x + kFarSize * .5f) / kFarSize, fv = (p.y + kFarSize * .5f) / kFarSize;
                    h = glm::mix(h, bicubic(out.farHeight, kFarN, fu, fv), sstep(0.f, 150.f, edge));
                }
                float d = waterDistance(p, u, v);
                h = shoreline(h, d);
                // Rivers and lower lochs in the DEM are not the loch surface: keep them above the water plane.
                if (d <= 0.f) h = std::max(h, .04f);
                out.height[size_t(z) * kGridN + x] = h;
            }
        });
        int T = std::max(2u, std::thread::hardware_concurrency() - 1);
        std::vector<std::thread> pool;
        for (int t = 0; t < T; t++)
            pool.emplace_back([&, t] {
                Eroder e{out.height, kGridN, kCellSize};
                e.droplets(2600000 / T, seed + 1000 + t);
            });
        for (auto& t : pool) t.join();
        std::vector<float> smooth = out.height;
        parallelRows(kGridN - 2, [&](int z0) {
            int z = z0 + 1;
            for (int x = 1; x < kGridN - 1; x++) {
                const float* r = &out.height[size_t(z) * kGridN + x];
                float h = r[0] * .4f + (r[-1] + r[1] + r[-kGridN] + r[kGridN]) * .15f;
                float u = float(x) / (kGridN - 1), v = float(z) / (kGridN - 1);
                vec2 p = (vec2(u, v) - .5f) * kWorldSize;
                float d = waterDistance(p, u, v);
                // Re-impose the waterline after erosion's deposits.
                if (d > -6.f) h = shoreline(h, d);
                if (d <= 0.f) h = std::max(h, .04f);
                smooth[size_t(z) * kGridN + x] = h;
            }
        });
        out.height.swap(smooth);
        std::filesystem::create_directories(std::filesystem::path(cachePath).parent_path());
        if (FILE* f = fopen(cachePath.c_str(), "wb")) {
            fwrite(&seed, 8, 1, f); fwrite(&version, 4, 1, f);
            fwrite(out.height.data(), 4, out.height.size(), f);
            fclose(f);
        }
    }
    buildMask(out, sd, cover);
    stbi_image_free(cover);
    return true;
}

}  // namespace wl::world