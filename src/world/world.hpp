// Scene data: environment state (explicit, not shader-only), terrain, placed vegetation & obstacles.
// Scene model: plain arrays per kind. Entity counts are small and homogeneous, an ECS would add nothing here.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "environment/reserve.hpp"
#include "environment/terrain/terrain_gen.hpp"

namespace wl::world {

// Lighting and weather are separate. The game has ONE fixed daylight: the sun stands at the same position for the whole
// expedition (no clock, no afternoon, dusk or night). Weather (cloud, mist, rain, wind) is a separate choice that never moves the sun.
struct Environment {
    // The fixed daylight: local solar time, day of year and latitude of Glen Affric in late September (the start of the red deer
    // rut). The sun therefore stands at about 30 degrees, almost due south: the highest, most even light the glen gets that week.
    static constexpr float kSolarHour = 12.0f;
    static constexpr float kDayOfYear = 270.f;
    static constexpr float kLatitude = 57.27f;
    static constexpr int kWeatherCount = 3;                   // weather presets: clear, misty, overcast showers
    static const char* weatherName(int preset);               // out-of-range values give the clear preset
    static const char* weatherNote(int preset);

    float cloudCover = .3f;     // 0 clear .. 1 overcast
    float fogDensity = .00035f; // per metre at base height
    float fogFalloff = .018f;
    float fogBase = 0.f;
    glm::vec2 windDir{.8f, .6f};
    float windStrength = .35f;
    float rain = 0.f;
    float wetness = 0.f;
    double time = 0;            // sim seconds (drives wind, water and cloud motion only; never the sun)
    // Derived, constant after construction
    glm::vec3 sunDir{0, 1, 0};
    glm::vec3 sunLux{0};        // illuminance on a perpendicular surface at ground level
    Environment();
    void update(float dt);                     // weather motion only: the sun does not move
    void setWeatherPreset(int preset);         // weather only (cloud, mist, rain, wind): the sun stays where it is
    float sunElevationDeg() const;
    float sunAzimuthDeg() const;               // from north, clockwise
};

struct InstanceData {
    glm::vec4 posScale;
    glm::vec4 quat;
    glm::vec4 extra;  // x tint 0..1, y wind phase
};

struct PlacedGroup {
    std::string model;
    std::vector<InstanceData> instances;
    float lod1Dist = 60.f, impostorDist = 0.f, cullDist = 300.f;
    float wind = 0.f;
    bool castShadow = true;
    bool impostors = false;
};

struct Obstacle { glm::vec2 pos; float radius; };

class World {
public:
    bool init(const std::string& cacheDir, const std::string& realworldDir, uint64_t seed);
    TerrainData terrain;
    Environment env;
    std::vector<PlacedGroup> groups;
    // Spatial hash over trees and boulders, used by the player and by animal steering.
    bool blocked(glm::vec2 p, float radius) const;
    glm::vec2 pushOut(glm::vec2 p, float radius) const;
    // Feeler steering: returns a corrected heading around obstacles, away from steep ground or water when `avoidWater`.
    glm::vec2 steer(glm::vec2 pos, glm::vec2 dir, float radius, bool avoidWater) const;
    float groundHeight(glm::vec2 p) const { return terrain.heightAt(p.x, p.y); }
    uint64_t seed = 0;
private:
    static constexpr float kHashCell = 16.f;
    static constexpr int kHashN = int(kWorldSize / kHashCell);
    std::vector<std::vector<Obstacle>> hash_;
    void addObstacle(glm::vec2 p, float r);
    void scatterAll();
};

}  // namespace wl::world
