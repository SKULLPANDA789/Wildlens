// Finding wildlife: how each species is marked on the minimap and the map (letter, shape, colour), and the "nearby wildlife" list that
// says what is around, how far, and which way. Pure logic (no GL, no ImGui), unit-tested; the HUD only draws what this computes.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace wl::game {

enum class MarkShape { Disc, Diamond, Square };   // mammals, birds, introduced safari wildlife

struct SpeciesMark {
    const char* speciesId;
    char letter;           // drawn inside the marker
    const char* group;     // "Red deer", "Fox", ... (the legend and the list name the group, not the individual)
    MarkShape shape;
    uint32_t rgb;          // 0xRRGGBB fill
    uint32_t textRgb;      // letter colour, chosen for contrast with the fill
};
const SpeciesMark& speciesMark(const std::string& speciesId);
const std::vector<SpeciesMark>& allSpeciesMarks();   // one row per species id (the three red deer rows share their group)

// WCAG-style contrast ratio between two 0xRRGGBB colours (1 = identical, 21 = black on white).
float contrastRatio(uint32_t a, uint32_t b);

struct AnimalPoint { int id = 0; std::string speciesId, name; glm::vec2 pos{0}; };

struct NearbyEntry {
    std::string group;        // "Red deer"
    std::string speciesId;    // the species of the nearest member
    int nearestId = 0;        // that member: what T/G/click will track
    int count = 0;            // how many of the group are in range
    float distanceM = 0.f;    // to the nearest member
    float bearingDeg = 0.f;   // compass, clockwise from north
    float relativeDeg = 0.f;  // from where the player faces, + = right
};

// The groups of animals within `maxRange` metres of the player, nearest group first, at most `maxEntries`. The three red deer
// species form one group. `yaw` is the player's facing (yaw 0 looks along +Z).
std::vector<NearbyEntry> nearbyGroups(const std::vector<AnimalPoint>& animals, glm::vec2 player, float yaw, float maxRange, size_t maxEntries);

// One entry per species (nearest member of each), nearest species first, over the whole reserve: what the G key cycles through.
std::vector<NearbyEntry> nearestPerSpecies(const std::vector<AnimalPoint>& animals, glm::vec2 player, float yaw);

// The entry after the one tracked (by `trackedId`'s species), wrapping round; the first entry if nothing matching is tracked.
// Returns nullptr if the list is empty.
const NearbyEntry* nextAfter(const std::vector<NearbyEntry>& list, const std::string& trackedSpeciesId);

// Short text for a list row: "Red deer x6   310 m NW".
std::string nearbyRowText(const NearbyEntry& e);

}  // namespace wl::game
