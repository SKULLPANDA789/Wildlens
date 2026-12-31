// Map maths for the minimap and the full map: world <-> screen conversion, bearings and distances. Pure logic (no GL, no UI)
// so it is unit-tested; the HUD only draws what this module computes.
//
// World axes as everywhere else: +X east, -Z north, metres. Yaw 0 faces +Z (south); the walker's forward vector is (sin yaw, cos yaw).
// Screen axes are pixels, x right, y DOWN.
#pragma once
#include <glm/glm.hpp>
#include <string>

namespace wl::world {

// A square or rectangular window onto the world. `rotation` turns the map so that a chosen direction points up the screen:
// 0 = north-up; pass `headingRotation(yaw)` for a map that always has the walker's facing direction at the top.
struct MapView {
    glm::vec2 centreWorld{0};    // world point shown at the middle of the rectangle (x, z)
    glm::vec2 centreScreen{0};   // pixel at the middle of the rectangle
    float metresPerPixel = 1.f;
    float rotation = 0.f;        // radians
    glm::vec2 toScreen(glm::vec2 world) const;
    glm::vec2 toWorld(glm::vec2 screen) const;
};

// Rotation that puts the direction the walker faces at the top of the screen.
float headingRotation(float yaw);

// Compass bearing in degrees clockwise from north (0 = N, 90 = E, 180 = S, 270 = W) of the walker's facing, and of a direction.
float facingBearingDeg(float yaw);
float bearingDeg(glm::vec2 from, glm::vec2 to);
// Signed angle in degrees from the walker's facing to the target direction, in (-180, 180]: positive = to the right.
float relativeBearingDeg(float yaw, glm::vec2 from, glm::vec2 to);
// "N", "NNE", "NE", ... for a compass bearing.
const char* compassLabel(float bearingDegrees);

// Horizontal distance in metres (the map is a plan view).
float horizontalDistance(glm::vec2 a, glm::vec2 b);
// "~140 m" style text: exact below 100 m, rounded to 10 m up to 1 km, then in kilometres.
std::string distanceText(float metres);

}  // namespace wl::world
