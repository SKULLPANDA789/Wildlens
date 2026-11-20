#include "world/reserve.hpp"

namespace wl::world {

// Centres follow the original layout (offsets from the start meadow and the loch) wherever that was already inside the reserve;
// the three that were not (bachelor stag, east fox, east heron) are moved onto suitable ground inside it.
const SpawnAreas& spawnAreas() {
    static const SpawnAreas a = {
        {"herd", -1312.f, 348.f, 320.f},           // open moor between the start meadow and the pine wood
        {"bachelor stag", -1200.f, -650.f, 350.f}, // open heather in the north of the reserve
        {"fox, pine edge", -1012.f, 608.f, 200.f},
        {"fox, east wood", -250.f, 420.f, 220.f},  // was beyond the southern edge
        {"hares", -1282.f, 448.f, 250.f},          // moor hummocks, spread across this radius
        {"heron, west shallows", -510.f, 930.f, 300.f},
        {"heron, east shallows", -120.f, 640.f, 200.f},
        {"mallards", -370.f, 800.f, 140.f},
        {"ptarmigan", -1452.f, -732.f, 500.f},     // the only ground above 200 m: the north-west corner
        {"elephants, loch shore", -905.f, 815.f, 55.f},      // the small clearing on the western shore of the loch (forest behind, water 20-60 m away), a short walk east of the trailhead
        {"lions, east heath", -330.f, -120.f, 230.f},        // open heather in the east, far from the deer meadow and the hare hummocks
        {"zebras, south-west plain", -1600.f, 720.f, 210.f}, // the widest stretch of open grass, west of the trailhead
    };
    return a;
}

const std::vector<PointOfInterest>& pointsOfInterest() {
    static const std::vector<PointOfInterest> p = {
        {"trailhead", "Trailhead", -1152.f, 768.f},
        {"shore", "Loch shore", -850.f, 800.f},
        {"meadow", "Deer meadow", -1312.f, 348.f},
        {"pine", "Pine edge", -1012.f, 608.f},
        {"hummocks", "Hare hummocks", -1282.f, 448.f},
        {"shallows", "Heron shallows", -510.f, 930.f},
        {"bay", "Duck bay", -370.f, 800.f},
        {"moor", "North moor", -1200.f, -650.f},
        {"ridge", "High ridge", -1650.f, -550.f},
        {"elephants", "Elephant shore", -905.f, 815.f},
        {"lions", "Lion heath", -330.f, -120.f},
        {"zebras", "Zebra plain", -1600.f, 720.f},
    };
    return p;
}

}  // namespace wl::world
