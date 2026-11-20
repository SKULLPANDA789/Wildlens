#include "world/world.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

#include "core/log.hpp"
#include "world/rng_scatter.hpp"

namespace wl::world {

// --- solar position and atmosphere-attenuated sun colour --------------------------------------
static glm::vec3 solarDirection(float hour, float day, float latDeg) {
    float decl = glm::radians(-23.44f) * std::cos(2.f * 3.14159265f / 365.f * (day + 10.f));
    float lat = glm::radians(latDeg);
    float H = glm::radians((hour - 12.f) * 15.f);
    float sinAlt = std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(H);
    float alt = std::asin(sinAlt);
    float cosAz = (std::sin(decl) - std::sin(alt) * std::sin(lat)) / (std::cos(alt) * std::cos(lat) + 1e-6f);
    float az = std::acos(std::clamp(cosAz, -1.f, 1.f));
    if (std::sin(H) > 0) az = 6.2831853f - az;  // azimuth from north, clockwise
    // World axes: +X east, -Z north, Y up. The glen runs east-west: evening sun looks down its length.
    return glm::normalize(glm::vec3(std::sin(az) * std::cos(alt), std::sin(alt), -std::cos(az) * std::cos(alt)));
}

static glm::vec3 sunIlluminanceAtGround(glm::vec3 L) {
    // Same medium as shaders/atmosphere.glsl, evaluated once on the CPU.
    constexpr float Rg = 6360.f, Rt = 6460.f;
    const glm::vec3 rs(5.802e-3f, 13.558e-3f, 33.1e-3f), oz(.650e-3f, 1.881e-3f, .085e-3f);
    glm::vec3 ro(0, Rg + .25f, 0);
    float b = glm::dot(ro, L), c = glm::dot(ro, ro) - Rt * Rt;
    float tMax = -b + std::sqrt(std::max(0.f, b * b - c));
    glm::vec3 od(0.f);
    int N = 40;
    float dt = tMax / N;
    for (int i = 0; i < N; i++) {
        glm::vec3 p = ro + L * ((i + .5f) * dt);
        float h = glm::length(p) - Rg;
        if (h < 0) return glm::vec3(0);
        float dR = std::exp(-h / 8.f), dM = std::exp(-h / 1.2f), dO = std::max(0.f, 1.f - std::abs(h - 25.f) / 15.f);
        od += (rs * dR + glm::vec3(4.44e-3f) * dM + oz * dO) * dt;
    }
    return glm::vec3(135000.f, 132000.f, 128000.f) * glm::exp(-od);
}

void Environment::update(float dt) {
    time += dt;
    hour += dt * timeScale / 60.f;
    sunDir = solarDirection(hour, dayOfYear, latitude);
    if (sunDir.y < -0.02f) sunUp = false; else sunUp = true;
    glm::vec3 Luse = sunDir;
    if (Luse.y < .01f) Luse = glm::normalize(glm::vec3(Luse.x, .01f, Luse.z));  // twilight: keep a dim source
    sunLux = sunIlluminanceAtGround(Luse) * glm::smoothstep(-.06f, .01f, sunDir.y);
    wetness = glm::mix(wetness, rain > .05f ? 1.f : wetness, std::min(1.f, dt * .05f));
    windDir = glm::normalize(windDir);
}

void Environment::setWeatherPreset(int p) {
    switch (p) {
        case 1:  // misty dawn
            hour = 6.75f; cloudCover = .2f; fogDensity = .0065f; fogFalloff = .055f; fogBase = 0;
            windStrength = .12f; rain = 0; wetness = .5f; windDir = glm::normalize(glm::vec2(-.8f, .3f));
            break;
        case 2:  // overcast, passing showers
            hour = 14.f; cloudCover = .92f; fogDensity = .0011f; fogFalloff = .012f; fogBase = 0;
            windStrength = .7f; rain = .8f; wetness = 1.f; windDir = glm::normalize(glm::vec2(.9f, -.45f));
            break;
        default:  // clear, golden evening
            hour = 16.55f; cloudCover = .32f; fogDensity = .00016f; fogFalloff = .02f; fogBase = 0;
            windStrength = .35f; rain = 0; wetness = 0; windDir = glm::normalize(glm::vec2(.8f, .6f));
            break;
    }
}

// --- placement --------------------------------------------------------------------------------
void World::addObstacle(glm::vec2 p, float r) {
    int cx = std::clamp(int((p.x + kWorldSize * .5f) / kHashCell), 0, kHashN - 1), cz = std::clamp(int((p.y + kWorldSize * .5f) / kHashCell), 0, kHashN - 1);
    hash_[size_t(cz) * kHashN + cx].push_back({p, r});
}
glm::vec2 World::pushOut(glm::vec2 p, float radius) const {
    int cx = int((p.x + kWorldSize * .5f) / kHashCell), cz = int((p.y + kWorldSize * .5f) / kHashCell);
    for (int z = std::max(0, cz - 1); z <= std::min(kHashN - 1, cz + 1); z++)
        for (int x = std::max(0, cx - 1); x <= std::min(kHashN - 1, cx + 1); x++)
            for (auto& o : hash_[size_t(z) * kHashN + x]) {
                glm::vec2 d = p - o.pos;
                float rr = o.radius + radius, l = glm::length(d);
                if (l < rr && l > 1e-4f) p = o.pos + d / l * rr;
            }
    return p;
}
bool World::blocked(glm::vec2 p, float radius) const { return glm::distance(pushOut(p, radius), p) > 1e-3f; }

glm::vec2 World::steer(glm::vec2 pos, glm::vec2 dir, float radius, bool avoidWater) const {
    auto bad = [&](glm::vec2 h, float dist) {
        glm::vec2 q = pos + h * dist;
        if (blocked(q, radius)) return true;
        float y = terrain.heightAt(q.x, q.y);
        if (avoidWater && y < kWaterLevel + .35f) return true;
        if (terrain.slopeAt(q.x, q.y) > .13f) return true;
        if (std::abs(q.x) > kWorldSize * .47f || std::abs(q.y) > kWorldSize * .47f) return true;
        return false;
    };
    static const float angles[] = {0.f, .35f, -.35f, .7f, -.7f, 1.1f, -1.1f, 1.6f, -1.6f, 2.2f, -2.2f, 3.14159f};
    for (float a : angles) {
        float c = std::cos(a), s = std::sin(a);
        glm::vec2 h(dir.x * c - dir.y * s, dir.x * s + dir.y * c);
        if (!bad(h, 3.f) && !bad(h, 7.f)) return h;
    }
    return -dir;
}

static glm::quat yawTilt(float yaw, float tilt, float tiltDir) {
    glm::quat q = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    if (tilt != 0.f) q = glm::angleAxis(tilt, glm::vec3(std::cos(tiltDir), 0, std::sin(tiltDir))) * q;
    return q;
}

void World::scatterAll() {
    const glm::vec2 lo(-kWorldSize * .5f + 70.f), hi(kWorldSize * .5f - 70.f);
    auto& T = terrain;
    auto instancesFor = [&](std::vector<ScatterPoint> pts, float sink, float tiltMax, const std::vector<PlacedGroup*>& targets, float obstacleR, uint64_t salt) {
        Pcg32 rng(seed ^ salt);
        for (auto& s : pts) {
            float h = T.heightAt(s.pos.x, s.pos.y);
            InstanceData d;
            d.posScale = glm::vec4(s.pos.x, h - sink * s.scale, s.pos.y, s.scale);
            glm::quat q = yawTilt(s.yaw, rng.range(-tiltMax, tiltMax), rng.range(0.f, 6.28f));
            d.quat = glm::vec4(q.x, q.y, q.z, q.w);
            d.extra = glm::vec4(rng.uniform(), rng.range(0.f, 6.28f), 0, 0);
            targets[size_t(s.variant) % targets.size()]->instances.push_back(d);
            if (obstacleR > 0) addObstacle(s.pos, obstacleR * s.scale);
        }
    };
    groups.clear();
    groups.reserve(64);
    auto add = [&](const char* model, float lod1, float imp, float cull, float wind, bool shadow, bool useImp) -> PlacedGroup* {
        PlacedGroup g;
        g.model = model; g.lod1Dist = lod1; g.impostorDist = imp; g.cullDist = cull; g.wind = wind; g.castShadow = shadow; g.impostors = useImp;
        groups.push_back(std::move(g));
        return &groups.back();
    };

    // Mature Scots pine, clumped by the forest mask.
    std::vector<PlacedGroup*> pines = {add("pine_tree_01_a", 95, 260, 3000, 1, true, true), add("pine_tree_01_b", 95, 260, 3000, 1, true, true), add("pine_tree_01_c", 95, 260, 3000, 1, true, true)};
    auto treePts = scatterJittered(lo, hi, 8.5f, seed + 1, 3, .72f, 1.18f, [&](glm::vec2 p) {
        float f = T.maskAt(p.x, p.y).r;
        if (T.heightAt(p.x, p.y) < 1.2f || T.slopeAt(p.x, p.y) > .34f) return 0.f;
        return f * f;
    });
    instancesFor(std::move(treePts), .08f, .03f, pines, .42f, 11);
    // A few lone "granny pines" stand out on open moor: strong photographic subjects.
    auto lonePts = scatterJittered(lo, hi, 95.f, seed + 2, 3, .85f, 1.25f, [&](glm::vec2 p) {
        auto m = T.maskAt(p.x, p.y);
        float h = T.heightAt(p.x, p.y);
        if (h < 2.5f || h > 300.f || T.slopeAt(p.x, p.y) > .2f) return 0.f;
        return .34f * (1.f - m.r);
    });
    instancesFor(std::move(lonePts), .08f, .03f, pines, .42f, 12);

    // Regeneration: saplings at the forest edge.
    std::vector<PlacedGroup*> saps = {add("pine_sapling_small_a", 25, 0, 110, .8f, true, false), add("pine_sapling_small_b", 25, 0, 110, .8f, true, false), add("pine_sapling_small_c", 25, 0, 110, .8f, true, false),
                                      add("fir_sapling_a", 25, 0, 110, .8f, true, false), add("fir_sapling_b", 25, 0, 110, .8f, true, false), add("fir_sapling_c", 25, 0, 110, .8f, true, false)};
    auto sapPts = scatterJittered(lo, hi, 8.f, seed + 3, 6, .9f, 2.2f, [&](glm::vec2 p) {
        float f = T.maskAt(p.x, p.y).r;
        if (T.heightAt(p.x, p.y) < 2.f || T.slopeAt(p.x, p.y) > .2f) return 0.f;
        return .10f + std::max(0.f, (1.f - std::abs(f - .35f) * 3.f)) * .3f;
    });
    instancesFor(std::move(sapPts), .03f, .05f, saps, .0f, 21);
    for (auto* g : saps) for (auto& i : g->instances) i.extra.x *= .22f;   // the sapling scans have a very bright twig map

    // Bracken/fern, in woodland and damp hollows.
    std::vector<PlacedGroup*> ferns = {add("fern", 22, 0, 85, .7f, false, false)};
    auto fernPts = scatterJittered(lo, hi, 5.f, seed + 4, 1, .7f, 1.5f, [&](glm::vec2 p) {
        auto m = T.maskAt(p.x, p.y);
        if (T.heightAt(p.x, p.y) < 1.5f || T.slopeAt(p.x, p.y) > .2f) return 0.f;
        return .55f * m.r + .25f * m.b * (1.f - m.g);
    });
    instancesFor(std::move(fernPts), .0f, .05f, ferns, 0.f, 31);
    for (auto& i : ferns[0]->instances) i.extra.x += 2.f;   // tint range above 2 marks autumn bracken for the shader

    // Rocks and glacial erratics.
    std::vector<PlacedGroup*> rocks = {add("mossy_rock_a_1", 60, 0, 700, 0, true, false), add("mossy_rock_a_2", 60, 0, 700, 0, true, false), add("mossy_rock_a_3", 60, 0, 700, 0, true, false),
                                       add("mossy_rock_b_1", 40, 0, 400, 0, true, false), add("mossy_rock_b_2", 40, 0, 400, 0, true, false), add("mossy_rock_b_3", 40, 0, 400, 0, true, false),
                                       add("boulder_1", 60, 0, 700, 0, true, false)};
    auto rockPts = scatterJittered(lo, hi, 19.f, seed + 5, 7, .55f, 2.3f, [&](glm::vec2 p) {
        float s = T.slopeAt(p.x, p.y), h = T.heightAt(p.x, p.y);
        if (h < 1.2f) return 0.f;
        return .05f + std::clamp((s - .05f) * 2.5f, 0.f, .4f) + T.maskAt(p.x, p.y).a * .3f;
    });
    instancesFor(std::move(rockPts), .22f, .35f, rocks, .55f, 41);
    // Shoreline stones.
    std::vector<PlacedGroup*> shoreRocks = {rocks[3], rocks[4], rocks[5]};
    auto shorePts = scatterJittered(lo, hi, 7.f, seed + 6, 3, .3f, .9f, [&](glm::vec2 p) {
        float h = T.heightAt(p.x, p.y);
        return (h > -.5f && h < 1.6f) ? .35f * T.maskAt(p.x, p.y).a : 0.f;
    });
    instancesFor(std::move(shorePts), .25f, .5f, shoreRocks, 0.f, 42);

    std::vector<PlacedGroup*> stumps = {add("stump", 40, 0, 300, 0, true, false)};
    auto stumpPts = scatterJittered(lo, hi, 34.f, seed + 7, 1, .7f, 1.1f, [&](glm::vec2 p) {
        if (T.heightAt(p.x, p.y) < 2.f || T.slopeAt(p.x, p.y) > .2f) return 0.f;
        return T.maskAt(p.x, p.y).r * .5f;
    });
    instancesFor(std::move(stumpPts), .05f, .05f, stumps, .55f, 51);
    size_t total = 0;
    for (auto& g : groups) total += g.instances.size();
    logInfo("Scattered %zu instances across %zu groups", total, groups.size());
}

bool World::init(const std::string& cacheDir, const std::string& rw, uint64_t s) {
    seed = s;
    if (!generateTerrain(terrain, cacheDir + "/terrain.bin", rw, seed)) return false;
    hash_.assign(size_t(kHashN) * kHashN, {});
    scatterAll();
    return true;
}

}  // namespace wl::world
