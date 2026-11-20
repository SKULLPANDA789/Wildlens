#include "game/nearby.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "world/mapview.hpp"

namespace wl::game {

const std::vector<SpeciesMark>& allSpeciesMarks() {
    // Chosen to stand out on every colour of the map (green wood, brown heather, blue water): a bright fill with a dark ring, and a
    // letter in whichever of black or white reads better on it (every pair is checked in the tests). Mammals are discs, birds diamonds, safari wildlife squares.
    static const std::vector<SpeciesMark> m = {
        {"RedDeerStag", 'D', "Red deer", MarkShape::Disc, 0xFFA630, 0x000000},
        {"RedDeerHind", 'D', "Red deer", MarkShape::Disc, 0xFFA630, 0x000000},
        {"RedDeerCalf", 'D', "Red deer", MarkShape::Disc, 0xFFA630, 0x000000},
        {"Fox", 'F', "Fox", MarkShape::Disc, 0xFF4A1C, 0x000000},   // black on this orange-red is 6.2:1; white would be 3.4:1
        {"MountainHare", 'H', "Mountain hare", MarkShape::Disc, 0xF2EFE6, 0x000000},
        {"Heron", 'G', "Grey heron", MarkShape::Diamond, 0x6EA8FF, 0x000000},
        {"Mallard", 'M', "Mallard", MarkShape::Diamond, 0x22E0C0, 0x000000},
        {"Ptarmigan", 'P', "Ptarmigan", MarkShape::Diamond, 0xFFFFFF, 0x000000},
        {"Elephant", 'E', "Elephant", MarkShape::Square, 0xC9A8FF, 0x000000},
        {"Lion", 'L', "Lion", MarkShape::Square, 0xFFD60A, 0x000000},
        {"Zebra", 'Z', "Zebra", MarkShape::Square, 0xFF78D2, 0x000000},   // pink, so that no two species rely on white alone (hare, ptarmigan)
    };
    return m;
}

const SpeciesMark& speciesMark(const std::string& id) {
    for (const auto& m : allSpeciesMarks()) if (id == m.speciesId) return m;
    static const SpeciesMark unknown{"?", '?', "Animal", MarkShape::Disc, 0xCCCCCC, 0x000000};
    return unknown;
}

static float luminance(uint32_t c) {
    auto lin = [](float v) { return v <= .03928f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); };
    return .2126f * lin(float((c >> 16) & 255) / 255.f) + .7152f * lin(float((c >> 8) & 255) / 255.f) + .0722f * lin(float(c & 255) / 255.f);
}

float contrastRatio(uint32_t a, uint32_t b) {
    const float la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + .05f) / (std::min(la, lb) + .05f);
}

static NearbyEntry makeEntry(const AnimalPoint& nearest, int count, glm::vec2 player, float yaw) {
    NearbyEntry e;
    e.group = speciesMark(nearest.speciesId).group;
    e.speciesId = nearest.speciesId;
    e.nearestId = nearest.id;
    e.count = count;
    e.distanceM = world::horizontalDistance(player, nearest.pos);
    e.bearingDeg = world::bearingDeg(player, nearest.pos);
    e.relativeDeg = world::relativeBearingDeg(yaw, player, nearest.pos);
    return e;
}

// Groups by the marker group (the three red deer are one), keeping the nearest member and a count of the members within range.
static std::vector<NearbyEntry> groupBy(const std::vector<AnimalPoint>& animals, glm::vec2 player, float yaw, float maxRange, bool bySpecies) {
    struct Acc { const AnimalPoint* nearest = nullptr; float d = 1e30f; int count = 0; };
    std::map<std::string, Acc> acc;
    for (const auto& a : animals) {
        const float d = world::horizontalDistance(player, a.pos);
        if (d > maxRange) continue;
        const std::string key = bySpecies ? a.speciesId : std::string(speciesMark(a.speciesId).group);
        Acc& c = acc[key];
        c.count++;
        if (d < c.d || (d == c.d && c.nearest && a.id < c.nearest->id)) { c.d = d; c.nearest = &a; }
    }
    std::vector<NearbyEntry> out;
    for (auto& kv : acc) out.push_back(makeEntry(*kv.second.nearest, kv.second.count, player, yaw));
    std::sort(out.begin(), out.end(), [](const NearbyEntry& x, const NearbyEntry& y) { return x.distanceM != y.distanceM ? x.distanceM < y.distanceM : x.nearestId < y.nearestId; });
    return out;
}

std::vector<NearbyEntry> nearbyGroups(const std::vector<AnimalPoint>& animals, glm::vec2 player, float yaw, float maxRange, size_t maxEntries) {
    auto v = groupBy(animals, player, yaw, maxRange, false);
    if (v.size() > maxEntries) v.resize(maxEntries);
    return v;
}

std::vector<NearbyEntry> nearestPerSpecies(const std::vector<AnimalPoint>& animals, glm::vec2 player, float yaw) {
    // The three red deer count as separate species here: the stag, the hind and the calf are each worth finding.
    return groupBy(animals, player, yaw, 1e9f, true);
}

const NearbyEntry* nextAfter(const std::vector<NearbyEntry>& list, const std::string& trackedSpeciesId) {
    if (list.empty()) return nullptr;
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].speciesId == trackedSpeciesId) return &list[(i + 1) % list.size()];
    return &list[0];
}

std::string nearbyRowText(const NearbyEntry& e) {
    char b[160];
    const std::string dist = world::distanceText(e.distanceM);
    if (e.count > 1) std::snprintf(b, sizeof b, "%s x%d   %s %s", e.group.c_str(), e.count, dist.c_str(), world::compassLabel(e.bearingDeg));
    else std::snprintf(b, sizeof b, "%s   %s %s", e.group.c_str(), dist.c_str(), world::compassLabel(e.bearingDeg));
    return b;
}

}  // namespace wl::game
