// The playable reserve: a 2,000 m x 2,000 m window of the real Glen Affric terrain. The rest of the 6.1 km elevation
// model stays as the distant backdrop, but nothing is placed in it and nobody can walk into it.
//
// This is a pure data module (no GL, no assets) so the bounds, the spawn plan and the points of interest can be unit-tested.
// World axes as everywhere else: +X east, -Z north, metres, origin at the centre of the DEM tile.
//
// Why this window (chosen from the real heightfield and cover masks, see sprint2.md s4): it contains the start meadow, the
// western bay of the loch with shallows and a reed-edge shore, a pine wood, open heather moor for the deer and hares, and
// high ground above 200 m (up to 358 m) in the north-west corner for ptarmigan and a viewpoint. About 10 % water, 38 % wood,
// 31 % heather, 8 % high ground; 88 % of it is walkable and connected to the start.
#pragma once
#include <glm/glm.hpp>
#include <vector>

namespace wl::world {

inline constexpr float kReserveMinX = -1900.f, kReserveMaxX = 100.f;
inline constexpr float kReserveMinZ = -900.f, kReserveMaxZ = 1100.f;

// How close to the line each kind of thing may get (metres).
inline constexpr float kPlayerInset = 0.f;      // the walker may reach the line itself
inline constexpr float kAnimalInset = 4.f;      // animals stay a few metres inside
inline constexpr float kSpawnInset = 30.f;      // spawns start well inside
inline constexpr float kScatterMargin = 0.f;    // vegetation is placed only inside the reserve; raise to add a visual buffer

struct Reserve {
    static glm::vec2 min() { return {kReserveMinX, kReserveMinZ}; }
    static glm::vec2 max() { return {kReserveMaxX, kReserveMaxZ}; }
    static glm::vec2 centre() { return (min() + max()) * .5f; }
    static float width() { return kReserveMaxX - kReserveMinX; }   // east-west
    static float depth() { return kReserveMaxZ - kReserveMinZ; }   // north-south
    static float areaKm2() { return width() * depth() * 1e-6f; }
    // `inset` shrinks the rectangle on every side.
    static bool contains(glm::vec2 p, float inset = 0.f) {
        return p.x >= kReserveMinX + inset && p.x <= kReserveMaxX - inset && p.y >= kReserveMinZ + inset && p.y <= kReserveMaxZ - inset;
    }
    static glm::vec2 clamp(glm::vec2 p, float inset = 0.f) {
        return {glm::clamp(p.x, kReserveMinX + inset, kReserveMaxX - inset), glm::clamp(p.y, kReserveMinZ + inset, kReserveMaxZ - inset)};
    }
    // Distance to the nearest edge: positive inside, negative outside.
    static float edgeDistance(glm::vec2 p) {
        float dx = glm::min(p.x - kReserveMinX, kReserveMaxX - p.x), dz = glm::min(p.y - kReserveMinZ, kReserveMaxZ - p.y);
        return glm::min(dx, dz);
    }
};

// Where each group of animals is placed: a search centre and radius. The placement code searches inside the circle for ground
// that suits the species and rejects anything outside the reserve (inset by kSpawnInset), so a radius may overhang the edge.
struct SpawnArea { const char* name; float x, z, radius; };
struct SpawnAreas {
    SpawnArea herd, bachelorStag, foxWood, foxEast, hares, heronWest, heronEast, mallards, ptarmigan;
    // Safari wildlife, introduced on purpose (not native to the Highlands). Each has its own designated ground, away from the
    // native species' areas: elephants by the loch, lions on the open heath in the east, zebras on the south-west plain.
    SpawnArea elephants, lions, zebras;
    const SpawnArea* begin() const { return &herd; }
    const SpawnArea* end() const { return &zebras + 1; }
};
const SpawnAreas& spawnAreas();

// Named places the map and the objective hints refer to.
struct PointOfInterest { const char* id; const char* label; float x, z; };
const std::vector<PointOfInterest>& pointsOfInterest();

}  // namespace wl::world
