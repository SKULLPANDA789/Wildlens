// The reserve is real ground: Copernicus DEM heights for Glen Affric, with deterministic sub-30 m relief and
// droplet erosion added on top, a shoreline from Sentinel-2, and land cover classified from the same image.
#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace wl::world {

inline constexpr int kGridN = 4097;             // core heightfield vertices per side (1.5 m)
inline constexpr float kWorldSize = 6144.f;     // metres, centred on 57.272 N, 4.965 W (Glen Affric)
inline constexpr float kCellSize = kWorldSize / (kGridN - 1);
inline constexpr float kWaterLevel = 0.f;       // loch surface, metres
inline constexpr int kFarN = 1025;            // far-ring height texture
inline constexpr int kFarMeshN = 512;           // far-ring mesh quads per side
inline constexpr float kFarSize = 48000.f;      // distant mountains ring (low-res mesh)

// Ecological masks, one texel per kMaskCell metres, RGBA8.
inline constexpr int kMaskN = 2049;
struct TerrainData {
    std::vector<float> height;   // kGridN^2
    std::vector<float> farHeight;
    std::vector<uint8_t> mask;   // R forest, G heather, B wetness/peat, A shore/shingle
    uint64_t seed = 0;

    float heightAt(float x, float z) const;  // bilinear, metres; clamps at the edge
    glm::vec3 normalAt(float x, float z) const;
    float slopeAt(float x, float z) const;   // 0 flat .. 1 vertical
    glm::vec4 maskAt(float x, float z) const;
    bool isWater(float x, float z) const { return heightAt(x, z) < kWaterLevel; }
};

// Builds or loads from `cachePath`. Erosion is the slow part, hence the cache.
bool generateTerrain(TerrainData& out, const std::string& cachePath, const std::string& realworldDir, uint64_t seed);

// Named locations used by spawning and the expedition (derived from the same analytic layout).
glm::vec2 lochCenter();
glm::vec2 startPoint();

}  // namespace wl::world
