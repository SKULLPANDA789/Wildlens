// Sky-view LUT, live environment cube, tileable noise. The fixed daylight and the weather flow through one Environment struct,
// so the sun direction/colour, sky, ambient light, fog colour and exposure all stay coherent.
#include <atomic>
#include <chrono>
#include <glm/gtc/matrix_transform.hpp>
#include <thread>
#include <vector>

#include "rendering/renderer/renderer.hpp"
#include "engine/rng_scatter.hpp"

namespace wl::render {

using glm::mat4; using glm::vec3; using glm::vec4;

void Renderer::buildCloudNoise() {
    // Tileable fbm from wrapped gradient noise; used by clouds, ripples, ground detail and macro colour variation.
    const int N = 512;
    std::vector<uint16_t> px(size_t(N) * N);
    auto grad = [](int x, int y, int period, int s, float dx, float dy) {
        x = ((x % period) + period) % period; y = ((y % period) + period) % period;
        Pcg32 r(uint64_t(x) * 73856093ULL ^ uint64_t(y) * 19349663ULL ^ uint64_t(s) * 83492791ULL);
        float a = r.uniform() * 6.2831853f;
        return std::cos(a) * dx + std::sin(a) * dy;
    };
    std::vector<float> f(size_t(N) * N, 0.f);
    float amp = 1.f, total = 0.f;
    for (int oct = 0, period = 8; oct < 6; oct++, period *= 2, amp *= .55f) {
        total += amp;
        // Pre-compute gradients per lattice cell to keep this quick at startup.
        std::vector<float> ca(size_t(period) * period), sa(size_t(period) * period);
        for (int y = 0; y < period; y++)
            for (int x = 0; x < period; x++) {
                Pcg32 r(uint64_t(x) * 73856093ULL ^ uint64_t(y) * 19349663ULL ^ uint64_t(oct) * 83492791ULL);
                float a = r.uniform() * 6.2831853f;
                ca[size_t(y) * period + x] = std::cos(a);
                sa[size_t(y) * period + x] = std::sin(a);
            }
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float u = float(x) / N * period, v = float(y) / N * period;
                int ix = int(u), iy = int(v);
                float fx = u - ix, fy = v - iy;
                auto g = [&](int X, int Y, float dx, float dy) {
                    size_t i = size_t(Y % period) * period + X % period;
                    return ca[i] * dx + sa[i] * dy;
                };
                float a = g(ix, iy, fx, fy), b = g(ix + 1, iy, fx - 1, fy), c = g(ix, iy + 1, fx, fy - 1), d = g(ix + 1, iy + 1, fx - 1, fy - 1);
                float U = fx * fx * fx * (fx * (fx * 6 - 15) + 10), V = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
                f[size_t(y) * N + x] += amp * (a + (b - a) * U + (c - a) * V + (a - b - c + d) * U * V);
            }
    }
    (void)grad;
    for (size_t i = 0; i < px.size(); i++) px[i] = uint16_t(glm::clamp(.5f + f[i] / total * 1.25f, 0.f, 1.f) * 65535.f);
    cloudNoise.create2D(GL_R16, N, N, 10);
    glTextureSubImage2D(cloudNoise.id, 0, 0, 0, N, N, GL_RED, GL_UNSIGNED_SHORT, px.data());
    glGenerateTextureMipmap(cloudNoise.id);
    cloudNoise.params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    cloudNoise.anisotropy(4.f);
}

static std::vector<uint8_t> marchHillShadow(const world::TerrainData& T, glm::vec3 sun) {
    using namespace world;
    const int N = 1024;
    std::vector<uint8_t> out(size_t(N) * N, 255);
    if (sun.y <= 0.f) sun = glm::normalize(glm::vec3(sun.x, .002f, sun.z));
    glm::vec2 dir = glm::normalize(glm::vec2(sun.x, sun.z));
    float slope = sun.y / std::max(glm::length(glm::vec2(sun.x, sun.z)), 1e-4f);
    auto farH = [&](float x, float z) {
        float fx = glm::clamp((x + kFarSize * .5f) / kFarSize, 0.f, 1.f) * (kFarN - 1.001f);
        float fz = glm::clamp((z + kFarSize * .5f) / kFarSize, 0.f, 1.f) * (kFarN - 1.001f);
        int ix = int(fx), iz = int(fz);
        fx -= ix; fz -= iz;
        const float* r = &T.farHeight[size_t(iz) * kFarN + ix];
        return (r[0] * (1 - fx) + r[1] * fx) * (1 - fz) + (r[kFarN] * (1 - fx) + r[kFarN + 1] * fx) * fz;
    };
    const float half = kWorldSize * .5f;
    int threads = std::max(2u, std::thread::hardware_concurrency() - 1);
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++)
        pool.emplace_back([&] {
            for (int y; (y = next++) < N;)
                for (int x = 0; x < N; x++) {
                    float wx = (float(x) + .5f) / N * kWorldSize - half, wz = (float(y) + .5f) / N * kWorldSize - half;
                    float h0 = T.heightAt(wx, wz) + 1.f;
                    // Clearance angle over the terrain along the sun's azimuth; soft penumbra near grazing rays.
                    float best = 1.f;
                    float d = 14.f;
                    while (d < 9000.f) {
                        float px = wx + dir.x * d, pz = wz + dir.y * d;
                        bool core = std::abs(px) < half && std::abs(pz) < half;
                        float h = core ? T.heightAt(px, pz) : farH(px, pz);
                        float ray = h0 + slope * d;
                        // Penumbra widens with distance, since the sun disk is about half a degree across.
                        float soft = std::max(2.f, d * .012f);
                        best = std::min(best, glm::clamp((ray - h) / soft + .5f, 0.f, 1.f));
                        if (best <= 0.f) break;
                        d *= 1.045f;
                    }
                    out[size_t(y) * N + x] = uint8_t(best * 255.f);
                }
        });
    for (auto& t : pool) t.join();
    return out;
}

void Renderer::updateHillShadow(const vec3& sun, bool force) {
    if (hillJob_.valid() && (force || hillJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        auto data = hillJob_.get();
        glTextureSubImage2D(hillShadow.id, 0, 0, 0, 1024, 1024, GL_RED, GL_UNSIGNED_BYTE, data.data());
    }
    if (hillJob_.valid()) return;
    if (!force && glm::dot(sun, hillSun_) > .99998f) return;   // about 0.35 degrees
    hillSun_ = sun;
    const auto* terrain = &world_->terrain;
    hillJob_ = std::async(std::launch::async, marchHillShadow, std::cref(*terrain), sun);
    if (force) {
        auto data = hillJob_.get();
        glTextureSubImage2D(hillShadow.id, 0, 0, 0, 1024, 1024, GL_RED, GL_UNSIGNED_BYTE, data.data());
    }
}

void Renderer::updateSky(const world::Environment& env, bool force) {
    updateHillShadow(env.sunDir, force);
    glBindTextureUnit(13, hillShadow.id);
    Camera neutral;
    neutral.pos = vec3(0, 40, 0);
    neutral.view = mat4(1.f);
    neutral.proj = reversedInfinitePerspective(glm::radians(90.f), 1.f, .1f);
    neutral.preExposure = 1.f;
    mat4 identity[4] = {mat4(1.f), mat4(1.f), mat4(1.f), mat4(1.f)};
    setUbo(neutral, identity, vec4(1.f), env, vec4(0, 0, 0, 1), 1.f, 64, 64, 0.f);
    glBindTextureUnit(12, cloudNoise.id);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbSkyView.id);
    glViewport(0, 0, skyView.w, skyView.h);
    pSkyView.use();
    pSkyView.set("uSunE", 135000.f);
    gl::drawFullscreen();
    glBindTextureUnit(11, skyView.id);

    if (force || --envCountdown_ <= 0) {
        envCountdown_ = 45;
        glBindFramebuffer(GL_FRAMEBUFFER, fbEnv.id);
        glViewport(0, 0, envCube.w, envCube.h);
        pEnvCube.use();
        pEnvCube.set("uGroundAlbedo", vec3(.11f, .085f, .05f));
        const vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        const vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
        mat4 proj(1.f);
        for (int f = 0; f < 6; f++) {
            glNamedFramebufferTextureLayer(fbEnv.id, GL_COLOR_ATTACHMENT0, envCube.id, 0, f);
            mat4 view = glm::lookAtRH(vec3(0), dirs[f], ups[f]);
            // uInvFace maps clip xy (with z=1) to a direction in world space.
            mat4 invFace(1.f);
            invFace[0] = vec4(glm::transpose(glm::mat3(view))[0], 0);
            invFace[1] = vec4(glm::transpose(glm::mat3(view))[1], 0);
            invFace[2] = vec4(-glm::transpose(glm::mat3(view))[2], 0);
            pEnvCube.set("uInvFace", invFace);
            gl::drawFullscreen();
        }
        glGenerateTextureMipmap(envCube.id);
    }
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

}  // namespace wl::render
