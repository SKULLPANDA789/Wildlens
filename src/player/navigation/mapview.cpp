#include "player/navigation/mapview.hpp"

#include <cmath>
#include <cstdio>

namespace wl::world {

namespace {
glm::vec2 rot(glm::vec2 v, float a) {
    float c = std::cos(a), s = std::sin(a);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}
}  // namespace

// World (x east, z south) -> screen (x right, y down). North-up: +x is right and -z (north) is up, so the offset from the centre
// maps straight across. A rotation then turns that picture about the centre.
glm::vec2 MapView::toScreen(glm::vec2 world) const { return centreScreen + rot((world - centreWorld) / metresPerPixel, rotation); }
glm::vec2 MapView::toWorld(glm::vec2 screen) const { return centreWorld + rot(screen - centreScreen, -rotation) * metresPerPixel; }

// The forward vector (sin yaw, cos yaw) must land on (0, -1), straight up. rot(f, phi) = (sin(yaw - phi), cos(yaw - phi)),
// which is (0, -1) when yaw - phi = pi.
float headingRotation(float yaw) { return yaw - 3.14159265358979f; }

float facingBearingDeg(float yaw) { return std::fmod(180.f - glm::degrees(yaw) + 720.f, 360.f); }

float bearingDeg(glm::vec2 from, glm::vec2 to) {
    glm::vec2 d = to - from;
    if (d.x == 0.f && d.y == 0.f) return 0.f;
    return std::fmod(glm::degrees(std::atan2(d.x, -d.y)) + 360.f, 360.f);   // north is -z
}

float relativeBearingDeg(float yaw, glm::vec2 from, glm::vec2 to) {
    float r = std::remainder(bearingDeg(from, to) - facingBearingDeg(yaw), 360.f);   // (-180, 180]
    return r <= -180.f ? 180.f : r;
}

const char* compassLabel(float b) {
    static const char* n[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
    float x = std::fmod(b + 360.f, 360.f);
    return n[int(std::floor(x / 22.5f + .5f)) % 16];
}

float horizontalDistance(glm::vec2 a, glm::vec2 b) { return glm::distance(a, b); }

std::string distanceText(float m) {
    char b[32];
    if (m < 100.f) std::snprintf(b, sizeof b, "%.0f m", m);
    else if (m < 1000.f) std::snprintf(b, sizeof b, "~%.0f m", std::round(m / 10.f) * 10.f);
    else std::snprintf(b, sizeof b, "~%.1f km", m / 1000.f);
    return b;
}

}  // namespace wl::world
