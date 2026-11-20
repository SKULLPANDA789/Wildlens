// Scene data: environment state (explicit, not shader-only), terrain, placed vegetation & obstacles.
// Scene model: plain arrays per kind. Entity counts are small and homogeneous, an ECS would add nothing here.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "world/terrain_gen.hpp"

namespace wl::world {

struct Environment {
    float hour = 18.3f;         // local solar time
    float dayOfYear = 270.f;    // late September, the start of the red deer rut
    float latitude = 57.27f;    // Glen Affric
    float cloudCover = .3f;     // 0 clear .. 1 overcast
    float fogDensity = .00035f; // per metre at base height
    float fogFalloff = .018f;
    float fogBase = 0.f;
    glm::vec2 windDir{.8f, .6f};
    float windStrength = .35f;
    float rain = 0.f;
    float wetness = 0.f;
    double time = 0;            // sim seconds
    float timeScale = 1.f / 20.f; // in-game hours advance slowly: 1 s real = this many in-game seconds * 3600^-1
    // Derived
    glm::vec3 sunDir{0, 1, 0};
    glm::vec3 sunLux{0};        // illuminance on a perpendicular surface at ground level
    bool sunUp = true;
    void update(float dt);
    void setWeatherPreset(int preset);  // 0 clear evening, 1 misty dawn, 2 overcast showers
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
