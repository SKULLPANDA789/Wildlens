// The environment: one fixed daylight plus the weather presets. Pure logic (no GL), unit-tested in tests/tests.cpp.
#include <algorithm>
#include <cmath>

#include "environment/world.hpp"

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
    // World axes: +X east, -Z north, Y up. The glen runs east-west.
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

// The one fixed daylight. Computed once: the sun never moves, so there is nothing to recompute per frame.
Environment::Environment() {
    sunDir = solarDirection(kSolarHour, kDayOfYear, kLatitude);
    sunLux = sunIlluminanceAtGround(sunDir);
}

void Environment::update(float dt) {
    time += dt;
    wetness = glm::mix(wetness, rain > .05f ? 1.f : wetness, std::min(1.f, dt * .05f));
    windDir = glm::normalize(windDir);
}

float Environment::sunElevationDeg() const { return glm::degrees(std::asin(std::clamp(sunDir.y, -1.f, 1.f))); }
float Environment::sunAzimuthDeg() const {
    float az = glm::degrees(std::atan2(sunDir.x, -sunDir.z));   // +X east, -Z north
    return az < 0.f ? az + 360.f : az;
}

const char* Environment::weatherName(int p) {
    static const char* names[kWeatherCount] = {"Clear", "Misty", "Overcast showers"};
    return names[p >= 0 && p < kWeatherCount ? p : 0];
}
const char* Environment::weatherNote(int p) {
    // One line each in the menu panel (about 60 characters), so the credits below it stay on screen at 900 pixels high.
    static const char* notes[kWeatherCount] = {
        "Bright daylight, broken cloud. Sharp shadows, clean colour.",
        "Cold mist on the loch, bright above it. Soft, low contrast.",
        "Grey cloud and showers. Flat light, rich colour."};
    return notes[p >= 0 && p < kWeatherCount ? p : 0];
}

// Weather only. Cloud, mist, rain, wind and ground wetness change; the sun position and strength do not.
void Environment::setWeatherPreset(int p) {
    switch (p) {
        case 1:  // misty
            cloudCover = .2f; fogDensity = .0065f; fogFalloff = .055f; fogBase = 0;
            windStrength = .12f; rain = 0; wetness = .5f; windDir = glm::normalize(glm::vec2(-.8f, .3f));
            break;
        case 2:  // overcast, passing showers
            cloudCover = .92f; fogDensity = .0011f; fogFalloff = .012f; fogBase = 0;
            windStrength = .7f; rain = .8f; wetness = 1.f; windDir = glm::normalize(glm::vec2(.9f, -.45f));
            break;
        default:  // clear
            cloudCover = .32f; fogDensity = .00016f; fogFalloff = .02f; fogBase = 0;
            windStrength = .35f; rain = 0; wetness = 0; windDir = glm::normalize(glm::vec2(.8f, .6f));
            break;
    }
}

}  // namespace wl::world
