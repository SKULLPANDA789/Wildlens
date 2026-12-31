// Automated tests for the pure logic. Run: build/Release/wl_tests.exe (from the repo root).
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>
#include <cstdio>
#include <glm/gtc/constants.hpp>
#include <set>
#include <string>

#include "engine/assets/format.hpp"
#include "engine/assets/manifest.hpp"
#include "audio/audio.hpp"
#include "audio/calls.hpp"
#include "audio/spatial.hpp"
#include "core/bindings.hpp"
#include "ui/controls/controls.hpp"
#include "player/navigation/nearby.hpp"
#include "player/movement/gaits.hpp"
#include "camera/rig/camera_rig.hpp"
#include "camera/photography/evaluate.hpp"
#include "camera/optics/optics.hpp"
#include <algorithm>

#include "camera/photography/png_meta.hpp"
#include "wildlife/shared/behaviour.hpp"
#include "wildlife/shared/perception.hpp"
#include "player/navigation/mapview.hpp"
#include "player/navigation/pathfind.hpp"
#include "environment/reserve.hpp"
#include "engine/rng_scatter.hpp"
#include "environment/world.hpp"

// The mixer under test logs through wl::logWrite, which the game defines next to the window code (core/platform.cpp, needs GL).
// The tests link the real mixer without a window, so they get a quiet stand-in: logging is not what is being checked.
namespace wl { void logWrite(const char*, const char*) {} }

static int gFails = 0, gChecks = 0;
#define CHECK(c)                                                  \
    do {                                                          \
        gChecks++;                                                \
        if (!(c)) { gFails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } \
    } while (0)
#define NEAR(a, b, eps) CHECK(std::abs((a) - (b)) <= (eps))

using namespace wl;

static void testOptics() {
    using namespace photo;
    // 50 mm on full frame: vertical FOV 2*atan(12/50) = 26.99 degrees.
    NEAR(glm::degrees(fovVertical(50)), 26.99f, 0.02f);
    NEAR(glm::degrees(fovVertical(400)), 3.44f, 0.01f);
    CHECK(fovVertical(24) > fovVertical(70));
    // EV100: f/16, 1/100 s, ISO 100 → sunny 16.
    NEAR(ev100(16, 1 / 100.f, 100), 14.64f, .01f);
    // One stop each way: double ISO lowers EV100 by one, doubling shutter time lowers it by one.
    NEAR(ev100(8, 1 / 100.f, 200), ev100(8, 1 / 100.f, 100) - 1.f, 1e-3f);
    NEAR(ev100(8, 1 / 50.f, 100), ev100(8, 1 / 100.f, 100) - 1.f, 1e-3f);
    NEAR(ev100(5.6f, 1 / 100.f, 100), ev100(8, 1 / 100.f, 100) - 1.03f, 0.02f);
    // Exposure reciprocity: equal EV gives equal H.
    NEAR(exposureH(ev100(8, 1 / 100.f, 100)), exposureH(ev100(5.657f, 1 / 200.f, 100)), 1e-5f);
    // Sunny 16: 18% grey in full sun lands near middle grey.
    float L = .18f * 100000.f / 3.14159f;
    float sig = L * exposureH(ev100(16, 1 / 100.f, 100));
    CHECK(sig > .1f && sig < .3f);
    // CoC: zero at focus, grows off-focus, shrinks when stopped down and with shorter lens.
    NEAR(cocMm(400, 5.6f, 30, 30), 0.f, 1e-5f);
    CHECK(cocMm(400, 5.6f, 30, 40) > cocMm(400, 11, 30, 40));
    CHECK(cocMm(400, 5.6f, 30, 40) > cocMm(100, 5.6f, 30, 40));
    // Depth of field grows with aperture number.
    auto a = depthOfField(200, 4, 30), b = depthOfField(200, 16, 30);
    CHECK(b.farM - b.nearM > a.farM - a.nearM);
    CHECK(a.nearM < 30 && a.farM > 30);
    // Lens model.
    auto& lenses = lensCatalogue();
    CHECK(lenses.size() >= 2);
    NEAR(widestAperture(lenses[1], 100), 4.5f, 1e-3f);
    NEAR(widestAperture(lenses[1], 400), 5.6f, 1e-3f);
    // Ladders are monotonic; clamping in nearestStop works beyond the ends.
    auto& s = shutterStops();
    for (size_t i = 1; i < s.size(); i++) CHECK(s[i] < s[i - 1]);
    CHECK(nearestStop(isoStops(), 1e7f) == int(isoStops().size()) - 1);
    CHECK(nearestStop(isoStops(), 1.f) == 0);
    CHECK(shutterLabel(1 / 250.f) == "1/250");
    // ISO noise rises.
    CHECK(noiseSigma(6400) > noiseSigma(100));
    // White balance: shooting at a low Kelvin setting cools the image (blue gain > red gain).
    auto wbLow = whiteBalanceGains(3200), wbHigh = whiteBalanceGains(8000);
    CHECK(wbLow.b > wbLow.r);
    CHECK(wbHigh.r > wbHigh.b);
    auto wb55 = whiteBalanceGains(5500);
    NEAR(wb55.r, wb55.b, .01f);
    // Bracing reduces sway.
    CHECK(handheldSway(400, true) < handheldSway(400, false));
}

static photo::PhotoMeasure goodShot() {
    photo::PhotoMeasure m;
    m.hasSubject = true; m.species = "red deer"; m.behaviour = "grazing";
    m.visibleFrac = .15f; m.occlusion = 0; m.cx = .4f; m.cy = .5f;
    m.headU = 1 / 3.f; m.headV = 1 / 3.f; m.headInFrame = m.headVisible = true;
    m.facing = .5f; m.cocSubjectMm = .01f; m.subjectLuma = .42f; m.distanceM = 60;
    m.momentValue = .7f; m.backgroundSeparation = .9f;
    return m;
}

static void testEvaluation() {
    using namespace photo;
    auto base = evaluatePhoto(goodShot());
    CHECK(base.overall >= 80);
    auto m = goodShot(); m.cocSubjectMm = .3f;   // missed focus lowers overall
    CHECK(evaluatePhoto(m).overall < base.overall - 5);
    m = goodShot(); m.subjectLuma = .03f;        // underexposed
    CHECK(evaluatePhoto(m).overall < base.overall - 5);
    m = goodShot(); m.disturbance = 1.f;         // harassing the animal must cost, and must be explained
    auto harass = evaluatePhoto(m);
    CHECK(harass.overall < base.overall);
    bool mentions = false;
    for (auto& r : harass.rows) if (r.label == "Field ethics" && r.score == 0) mentions = true;
    CHECK(mentions);
    m = goodShot(); m.distanceM = 20; m.disturbance = 0;  // close but undisturbed is not penalised
    NEAR(float(evaluatePhoto(m).overall), float(base.overall), .01f);
    PhotoMeasure none;                            // empty frame gets no stars
    CHECK(evaluatePhoto(none).stars == 0);
    m = goodShot(); m.motionBlurFrac = .05f;
    CHECK(evaluatePhoto(m).overall < base.overall);
    m = goodShot(); m.headU = .5f; m.headV = .5f; // dead-centre is allowed but scores lower for composition
    CHECK(evaluatePhoto(m).rows[2].score < base.rows[2].score);
    for (auto& r : base.rows) CHECK(!r.note.empty());
}

static void testPerception() {
    using namespace wildlife;
    SenseProfile deer{110, 45, .06f, .35f};
    Stimulus far; far.distance = 300; far.playerSpeed = 1.5f;
    CHECK(disturbanceRate(deer, far) == 0.f);
    Stimulus walk; walk.distance = 70; walk.playerSpeed = 1.6f;
    Stimulus crawl = walk; crawl.crouched = true; crawl.playerSpeed = .6f;
    Stimulus run = walk; run.playerSpeed = 5.f;
    CHECK(disturbanceRate(deer, run) > disturbanceRate(deer, walk));
    CHECK(disturbanceRate(deer, walk) > disturbanceRate(deer, crawl));
    Stimulus up = walk, down = walk;
    up.windFromPlayer = 1; down.windFromPlayer = -1;
    CHECK(disturbanceRate(deer, up) > disturbanceRate(deer, down));
    // Approach → alert → flee; retreat → settle. Deterministic.
    DisturbanceState d;
    Stimulus close; close.distance = 25; close.playerSpeed = 3.f;
    bool sawAlert = false, sawFlee = false;
    for (int i = 0; i < 600 && !sawFlee; i++) {
        stepDisturbance(d, deer, close, 1 / 30.f);
        sawAlert |= d.awareness == Awareness::Alert;
        sawFlee |= d.awareness == Awareness::Flee;
    }
    CHECK(sawAlert && sawFlee);
    Stimulus away; away.distance = 400;
    for (int i = 0; i < 30 * 60; i++) stepDisturbance(d, deer, away, 1 / 30.f);
    CHECK(d.awareness == Awareness::Calm);
    CHECK(d.level < .15f);
}

static void testScatter() {
    auto a = scatterJittered({0, 0}, {100, 100}, 2, 7, 3, .8f, 1.2f, [](glm::vec2 p) { return p.x < 50 ? 1.f : 0.f; });
    auto b = scatterJittered({0, 0}, {100, 100}, 2, 7, 3, .8f, 1.2f, [](glm::vec2 p) { return p.x < 50 ? 1.f : 0.f; });
    CHECK(a.size() == b.size());
    CHECK(!a.empty());
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); i++) same = a[i].pos == b[i].pos && a[i].variant == b[i].variant;
    CHECK(same);
    for (auto& p : a) CHECK(p.pos.x < 50.f);
    auto c = scatterJittered({0, 0}, {100, 100}, 2, 8, 3, .8f, 1.2f, [](glm::vec2) { return 1.f; });
    CHECK(c[0].pos != a[0].pos);
    Pcg32 r1(5), r2(5);
    for (int i = 0; i < 100; i++) CHECK(r1.next() == r2.next());
}

static void testManifest() {
    std::vector<assets::ManifestEntry> m;
    std::string err;
    CHECK(assets::loadManifest("assets/manifest.csv", m, err));
    if (!err.empty()) printf("manifest: %s\n", err.c_str());
    CHECK(assets::findEntry(m, "RedDeerStag") != nullptr);
    std::vector<assets::ManifestEntry> bad;
    CHECK(!assets::parseManifest("h\na,b,c,d,e,maybe,g\n", bad, err));
    bad.clear();
    CHECK(!assets::parseManifest("h\nonly,three,fields\n", bad, err));
}

// --- Sprint 2, S2-03: the 2 km x 2 km reserve ---------------------------------------------------------------------
static void testReserve() {
    using namespace world;
    // Exactly 2,000 m x 2,000 m = 4 km2.
    NEAR(Reserve::width(), 2000.f, 1e-3f);
    NEAR(Reserve::depth(), 2000.f, 1e-3f);
    NEAR(Reserve::areaKm2(), 4.f, 1e-4f);
    // Inside / outside, with and without an inset.
    CHECK(Reserve::contains(Reserve::centre()));
    CHECK(Reserve::contains(Reserve::min()) && Reserve::contains(Reserve::max()));
    CHECK(!Reserve::contains(Reserve::min() - glm::vec2(.01f, 0.f)));
    CHECK(!Reserve::contains(Reserve::max() + glm::vec2(0.f, .01f)));
    CHECK(!Reserve::contains(Reserve::min(), 1.f));              // the corner is not inside once inset by a metre
    CHECK(Reserve::contains(Reserve::min() + glm::vec2(1.f), 1.f));
    // Clamp: idempotent, lands inside, and leaves interior points alone.
    glm::vec2 far(5000.f, -7000.f);
    CHECK(Reserve::contains(Reserve::clamp(far)));
    CHECK(Reserve::clamp(Reserve::clamp(far)) == Reserve::clamp(far));
    CHECK(Reserve::clamp(Reserve::centre()) == Reserve::centre());
    CHECK(Reserve::contains(Reserve::clamp(far, kAnimalInset), kAnimalInset));
    // Edge distance: +ve inside, 0 on the line, -ve outside.
    NEAR(Reserve::edgeDistance(Reserve::centre()), 1000.f, 1e-3f);
    NEAR(Reserve::edgeDistance({kReserveMinX, 0.f}), 0.f, 1e-3f);
    CHECK(Reserve::edgeDistance({kReserveMaxX + 10.f, 0.f}) < 0.f);
    // A walker pushed at the boundary in any direction stays inside.
    for (int i = 0; i < 360; i += 15) {
        glm::vec2 p = Reserve::centre() + 5000.f * glm::vec2(std::cos(glm::radians(float(i))), std::sin(glm::radians(float(i))));
        CHECK(Reserve::contains(Reserve::clamp(p, kPlayerInset)));
    }
    // The start meadow and the loch centre are inside, comfortably (coordinates as in terrain_gen.cpp startPoint()/lochCenter()).
    CHECK(Reserve::contains({-1152.f, 768.f}, 250.f));
    CHECK(Reserve::contains({-250.f, 820.f}, 150.f));
    // Every animal spawn area is centred inside the reserve with the spawn inset.
    for (const SpawnArea* a = spawnAreas().begin(); a != spawnAreas().end(); ++a) {
        CHECK(a->radius > 0.f);
        CHECK(Reserve::contains({a->x, a->z}, kSpawnInset));
    }
    // Every point of interest is inside, and the ids are unique.
    auto& poi = pointsOfInterest();
    CHECK(poi.size() >= 6);
    for (size_t i = 0; i < poi.size(); i++) {
        CHECK(Reserve::contains({poi[i].x, poi[i].z}, kSpawnInset));
        for (size_t j = i + 1; j < poi.size(); j++) CHECK(std::string(poi[i].id) != poi[j].id);
    }
}

static void testPathfind() {
    using namespace world;
    // Open ground: a straight line.
    auto open = [](glm::vec2) { return true; };
    auto p = findPath({5, 5}, {95, 95}, {0, 0}, {100, 100}, 2.f, open);
    CHECK(p.size() == 2);
    NEAR(pathLength(p), glm::distance(glm::vec2(5, 5), glm::vec2(95, 95)), .5f);
    // A wall across the middle (x 48..52, y above 10) with one gap at the low-y end: the path must go through the gap, never
    // through the wall. The planner decides walkability per 2 m cell, so the check snaps to cell centres the same way.
    auto wall = [](glm::vec2 q) { return !(q.x > 48.f && q.x < 52.f && q.y > 10.f); };
    auto snapped = [&](glm::vec2 m) { return glm::vec2(std::floor(m.x / 2.f) * 2.f + 1.f, std::floor(m.y / 2.f) * 2.f + 1.f); };
    auto q = findPath({10, 50}, {90, 50}, {0, 0}, {100, 100}, 2.f, wall);
    CHECK(q.size() >= 3);
    CHECK(pathLength(q) > 100.f);                                  // far longer than the 80 m straight line: it goes round
    CHECK(pathLength(q) < 130.f);                                  // but not by much (the shortest route is about 114 m)
    bool crossesWall = false;
    for (size_t i = 1; i < q.size(); i++)
        for (int s = 0; s <= 80; s++)
            if (!wall(snapped(glm::mix(q[i - 1], q[i], s / 80.f)))) crossesWall = true;
    CHECK(!crossesWall);
    // Sealed goal: unreachable, and deterministic.
    auto sealed = [](glm::vec2 s) { return !(s.x > 48.f && s.x < 52.f); };
    CHECK(findPath({10, 50}, {90, 50}, {0, 0}, {100, 100}, 2.f, sealed).empty());
    auto q2 = findPath({10, 50}, {90, 50}, {0, 0}, {100, 100}, 2.f, wall);
    CHECK(q2.size() == q.size());
    for (size_t i = 0; i < q.size() && i < q2.size(); i++) CHECK(q[i] == q2[i]);
}

// --- Sprint 2, S2-04: map projection, bearings, distances --------------------------------------------------------
static void testMapView() {
    using namespace world;
    const float pi = glm::pi<float>();
    MapView v;
    v.centreWorld = {-1000.f, 400.f};
    v.centreScreen = {500.f, 300.f};
    v.metresPerPixel = 2.f;
    // The world point at the centre lands on the centre pixel; the screen centre maps back.
    CHECK(v.toScreen(v.centreWorld) == v.centreScreen);
    CHECK(v.toWorld(v.centreScreen) == v.centreWorld);
    // North-up: 100 m east is 50 px right of the centre; 100 m north (-z) is 50 px UP (smaller y); south is down.
    NEAR(v.toScreen({-900.f, 400.f}).x, 550.f, 1e-3f);
    NEAR(v.toScreen({-900.f, 400.f}).y, 300.f, 1e-3f);
    NEAR(v.toScreen({-1000.f, 300.f}).y, 250.f, 1e-3f);
    NEAR(v.toScreen({-1000.f, 500.f}).y, 350.f, 1e-3f);
    // Round trip at the four corners of the reserve and at a rotated heading: world -> screen -> world.
    for (float rot : {0.f, 0.7f, -2.1f, pi}) {
        v.rotation = rot;
        for (glm::vec2 p : {Reserve::min(), Reserve::max(), glm::vec2(kReserveMinX, kReserveMaxZ), glm::vec2(kReserveMaxX, kReserveMinZ), glm::vec2(-1152.f, 768.f)}) {
            glm::vec2 q = v.toWorld(v.toScreen(p));
            NEAR(q.x, p.x, .01f);
            NEAR(q.y, p.y, .01f);
        }
    }
    // Scale is preserved by rotation: 200 m is 100 px at any heading.
    for (float yaw = -3.f; yaw < 3.2f; yaw += .4f) {
        v.rotation = headingRotation(yaw);
        NEAR(glm::distance(v.toScreen(v.centreWorld + glm::vec2(200.f, 0.f)), v.centreScreen), 100.f, .01f);
    }
    // Heading-up: whatever way the walker faces, a point straight ahead appears straight above the centre, and a point
    // to the walker's right appears to the right.
    for (float yaw = -3.f; yaw < 3.2f; yaw += .37f) {
        v.rotation = headingRotation(yaw);
        glm::vec2 fwd(std::sin(yaw), std::cos(yaw)), right(-fwd.y, fwd.x);   // updatePlayer: right = (-fwd.y, fwd.x)
        glm::vec2 ahead = v.toScreen(v.centreWorld + fwd * 300.f), side = v.toScreen(v.centreWorld + right * 300.f);
        NEAR(ahead.x, 500.f, .01f);
        NEAR(ahead.y, 300.f - 150.f, .01f);
        CHECK(side.x > 500.f + 100.f);
        NEAR(side.y, 300.f, .01f);
    }
    // Bearings: clockwise from north. North is -z, east is +x.
    glm::vec2 o(0.f, 0.f);
    NEAR(bearingDeg(o, {0.f, -50.f}), 0.f, 1e-3f);
    NEAR(bearingDeg(o, {50.f, 0.f}), 90.f, 1e-3f);
    NEAR(bearingDeg(o, {0.f, 50.f}), 180.f, 1e-3f);
    NEAR(bearingDeg(o, {-50.f, 0.f}), 270.f, 1e-3f);
    NEAR(bearingDeg(o, {50.f, -50.f}), 45.f, 1e-3f);
    // Facing bearing agrees with the compass tape: yaw pi faces north (0), yaw 0 faces south (180), yaw pi/2 faces east (90).
    NEAR(facingBearingDeg(pi), 0.f, 1e-3f);
    NEAR(facingBearingDeg(0.f), 180.f, 1e-3f);
    NEAR(facingBearingDeg(pi * .5f), 90.f, 1e-3f);
    // Relative bearing: a target dead ahead is 0, to the right is positive, behind is 180, wraps correctly.
    NEAR(relativeBearingDeg(pi, o, {0.f, -80.f}), 0.f, 1e-3f);      // facing north, target north
    NEAR(relativeBearingDeg(pi, o, {80.f, 0.f}), 90.f, 1e-3f);      // facing north, target east = right
    NEAR(relativeBearingDeg(pi, o, {-80.f, 0.f}), -90.f, 1e-3f);    // west = left
    NEAR(std::abs(relativeBearingDeg(pi, o, {0.f, 80.f})), 180.f, 1e-3f);
    NEAR(relativeBearingDeg(0.f, o, {0.f, 80.f}), 0.f, 1e-3f);      // facing south, target south
    // The same facing and target must agree between the map and the bearing maths: the target's screen angle from "up".
    for (float yaw = -3.f; yaw < 3.2f; yaw += .5f)
        for (glm::vec2 t : {glm::vec2(100.f, 30.f), glm::vec2(-70.f, -90.f), glm::vec2(10.f, 120.f)}) {
            v.centreWorld = o;
            v.rotation = headingRotation(yaw);
            glm::vec2 d = v.toScreen(t) - v.centreScreen;
            float screenAngle = glm::degrees(std::atan2(d.x, -d.y));   // 0 = up, + = right
            NEAR(std::remainder(screenAngle - relativeBearingDeg(yaw, o, t), 360.f), 0.f, .01f);
        }
    // Compass labels and distance text.
    CHECK(std::string(compassLabel(0.f)) == "N");
    CHECK(std::string(compassLabel(359.f)) == "N");
    CHECK(std::string(compassLabel(90.f)) == "E");
    CHECK(std::string(compassLabel(225.f)) == "SW");
    CHECK(std::string(compassLabel(350.f)) == "N");
    CHECK(std::string(compassLabel(340.f)) == "NNW");
    NEAR(horizontalDistance({3.f, 0.f}, {0.f, 4.f}), 5.f, 1e-4f);
    CHECK(distanceText(42.4f) == "42 m");
    CHECK(distanceText(143.f) == "~140 m");
    CHECK(distanceText(1450.f) == "~1.4 km" || distanceText(1450.f) == "~1.5 km");
}

// --- Sprint 2, S2-05: species behaviour (pure: the disturbance meter + the Brain, no animation or rendering) ---------
namespace {
struct Approach {
    float alertAt = -1, withdrawAt = -1, fleeAt = -1;   // distance (m) at which each reaction began, -1 = never happened
    float flightM = 0, fleeSpeedSeen = 0, recoverS = -1;
    bool withdrew = false, fled = false, watchedBeforeFlee = false;
    std::string modes;                                   // the order modes were entered, e.g. "WFR"
    unsigned long long hash = 1469598103934665603ull;
};

// One animal on a line, the player walking at it from `start` metres, then standing, then walking away; the animal moves
// along the line only while withdrawing or fleeing. Same step and the same meter and Brain code as the game.
Approach runApproach(const std::string& species, wildlife::SenseProfile base, float speed, bool crouched, float start = 160.f) {
    using namespace wildlife;
    const BehaviourProfile& prof = profileFor(species);
    SenseProfile sense = applyProfile(base, prof);
    DisturbanceState dist;
    BrainState brain;
    Approach r;
    const float dt = 1.f / 30.f;
    float gap = start, animalSpeed = 0.f, fleeRun = 0.f, standT = 0.f, retreatT = 0.f, approachT = 0.f;
    bool retreating = false;
    float runTarget = prof.fleeSpeed > 0.f ? prof.fleeSpeed : 8.f;
    BrainMode last = BrainMode::Calm;
    for (int i = 0; i < 30 * 600 && !(retreating && brain.mode == BrainMode::Calm && dist.awareness == Awareness::Calm); i++) {
        Stimulus st;
        st.distance = gap;
        st.playerSpeed = retreating ? 1.5f : (brain.mode == BrainMode::Fleeing && standT > 0.f ? 0.f : speed);
        st.crouched = crouched;
        stepDisturbance(dist, sense, st, dt);
        BrainInput in;
        in.awareness = dist.awareness; in.level = dist.level; in.fleeRun = fleeRun; in.dt = dt;
        BrainOutput o = brainStep(brain, prof, in);
        if (o.flightEndedEarly) { dist.awareness = Awareness::Alert; dist.level = std::min(dist.level, prof.fleeAt * .9f); }
        if (o.mode != last) {
            r.modes += o.mode == BrainMode::Watching ? 'W' : o.mode == BrainMode::Withdrawing ? 'D' : o.mode == BrainMode::Fleeing ? 'F' : o.mode == BrainMode::Recovering ? 'R' : 'C';
            if (!retreating) {
                if (o.mode == BrainMode::Watching && r.alertAt < 0) r.alertAt = gap;
                if (o.mode == BrainMode::Withdrawing && r.withdrawAt < 0) r.withdrawAt = gap;
                if (o.mode == BrainMode::Fleeing && r.fleeAt < 0) { r.fleeAt = gap; r.fled = true; }
            }
            if (o.mode == BrainMode::Withdrawing) r.withdrew = true;
            if (o.mode == BrainMode::Fleeing && last == BrainMode::Watching) r.watchedBeforeFlee = true;
            if (o.flightStarted) fleeRun = 0.f;
            last = o.mode;
        }
        // The animal: accelerate toward the commanded speed (flight: its own acceleration) and move away from the player.
        float target = o.mode == BrainMode::Fleeing ? runTarget : o.speed;
        float accel = o.mode == BrainMode::Fleeing ? prof.fleeAccel : 4.f;
        animalSpeed += std::clamp(target - animalSpeed, -accel * 1.5f * dt, accel * dt);
        if (o.mode == BrainMode::Fleeing) { fleeRun += animalSpeed * dt; r.fleeSpeedSeen = std::max(r.fleeSpeedSeen, animalSpeed); r.flightM = fleeRun; }
        gap += animalSpeed * dt;
        // The player: walk in, stop when it runs, then (after 3 s) walk away at 1.5 m/s.
        if (!retreating) {
            if (brain.mode == BrainMode::Fleeing) standT += dt; else gap -= speed * dt;
            approachT += dt;
            // Retreat after the flight, on contact, or after five minutes of a slow approach that never provokes a run
            // (a fox that simply keeps its distance from a crouching walker).
            if (standT > 3.f || gap < 2.f || approachT > 300.f) retreating = true;
        } else {
            gap += 1.5f * dt;
            retreatT += dt;
        }
        r.hash = (r.hash ^ (unsigned long long)(gap * 1000.f)) * 1099511628211ull;
        r.hash = (r.hash ^ (unsigned long long)int(brain.mode)) * 1099511628211ull;
        if (retreating && brain.mode == BrainMode::Calm) r.recoverS = retreatT;
    }
    if (retreating && brain.mode == BrainMode::Calm) r.recoverS = retreatT;
    return r;
}
}  // namespace

static void testBehaviour() {
    using namespace wildlife;
    struct Sp { const char* id; SenseProfile s; };
    const Sp sp[] = {{"RedDeerHind", senseFor("RedDeerHind")}, {"RedDeerStag", senseFor("RedDeerStag")}, {"RedDeerCalf", senseFor("RedDeerCalf")}, {"MountainHare", senseFor("MountainHare")}, {"Fox", senseFor("Fox")}};
    struct Gt { const char* name; float v; bool crouch; };
    // The speeds the wildlife hears (game::gait::perceivedSpeed), which is what the game feeds the noise model.
    const Gt gaits[] = {{"walk", game::gait::perceivedSpeed(game::gait::kWalk), false}, {"crouch", game::gait::kCrouch, true}, {"sprint", game::gait::perceivedSpeed(game::gait::kSprint), false}};
    Approach res[5][3];
    for (int i = 0; i < 5; i++)
        for (int g = 0; g < 3; g++) {
            res[i][g] = runApproach(sp[i].id, sp[i].s, gaits[g].v, gaits[g].crouch);
            Approach again = runApproach(sp[i].id, sp[i].s, gaits[g].v, gaits[g].crouch);
            CHECK(again.hash == res[i][g].hash);                               // deterministic
            const Approach& a = res[i][g];
            printf("BEHAVIOUR %-12s %-6s alert@%5.1fm withdraw@%5.1fm flee@%5.1fm flight=%5.1fm peakSpeed=%4.1f m/s recovered after %5.1f s  modes=%s\n", sp[i].id, gaits[g].name, a.alertAt, a.withdrawAt, a.fleeAt, a.flightM, a.fleeSpeedSeen, a.recoverS, a.modes.c_str());
            CHECK(a.alertAt > 0.f);                                            // every species notices an approach
            CHECK(a.recoverS >= 0.f && a.recoverS < 240.f);                    // and settles again within four minutes of retreat
            if (a.fled) CHECK(a.modes.find('F') != std::string::npos && a.modes.find('R') != std::string::npos);   // a flight always ends in a period on guard
            CHECK(a.modes.empty() || a.modes[0] == 'W' || a.modes[0] == 'F');                                       // it starts by watching (or, if startled, running)
        }
    const Approach& deerW = res[0][0], &hareW = res[3][0], &foxW = res[4][0];
    // Quieter approaches are noticed later; noisy ones earlier (the shared meter), for every species.
    for (int i = 0; i < 5; i++) CHECK(res[i][1].alertAt < res[i][0].alertAt && res[i][0].alertAt < res[i][2].alertAt + 1e-3f);
    // Distinct reactions to the same walking approach.
    CHECK(deerW.alertAt > foxW.alertAt && foxW.alertAt > hareW.alertAt);       // the deer notices from furthest, the hare from nearest
    CHECK(deerW.withdrew && !hareW.withdrew && foxW.withdrew);                 // deer and fox move off warily; the hare never walks away
    CHECK(hareW.fled && hareW.fleeAt < foxW.alertAt && hareW.fleeAt < 30.f);   // the hare holds still until the intruder is very close
    CHECK(hareW.fleeSpeedSeen > deerW.fleeSpeedSeen);                          // and then bursts away faster than the deer (9 vs 8 m/s)
    CHECK(std::abs(hareW.flightM - profileFor("MountainHare").escapeDistance) < 8.f);   // runs about 60 m, then stops
    CHECK(!deerW.fled || deerW.flightM > 40.f);                                // deer that run keep running
    CHECK(hareW.recoverS > foxW.recoverS);                                     // the hare stays frozen longer than the fox stays wary
    CHECK(profileFor("MountainHare").zigzagAmp > 0.f && profileFor("Fox").zigzagAmp == 0.f);
    // Species without a profile keep the generic path; the three birds have theirs since Sprint 3 (testFlyers).
    CHECK(profileFor("Unprofiled").style == ReactionStyle::Generic);
    CHECK(profileFor("Heron").style == ReactionStyle::WaderStalk && profileFor("Mallard").style == ReactionStyle::FlockSwim && profileFor("Ptarmigan").style == ReactionStyle::SitTight);
    CHECK(profileFor("RedDeerCalf").style == ReactionStyle::WatchWalkRun && profileFor("RedDeerStag").herdAlarm);
    // Brain edge cases: a flight that ends because the meter drops goes through Recovering, never straight to Calm; a lone
    // Calm animal that is startled into Flee goes straight to Fleeing; relaxing takes the profile's hold time.
    {
        BrainState b;
        const BehaviourProfile& p = profileFor("RedDeerHind");
        BrainInput in;
        in.awareness = Awareness::Flee; in.level = 1.f;
        CHECK(brainStep(b, p, in).flightStarted && b.mode == BrainMode::Fleeing);
        in.awareness = Awareness::Calm; in.level = 0.f;
        CHECK(brainStep(b, p, in).mode == BrainMode::Recovering);
        int steps = 0;
        while (b.mode != BrainMode::Calm && steps++ < 1000) brainStep(b, p, in);
        CHECK(std::abs(float(steps) / 30.f - p.recoverySeconds) < .2f);
    }
}

// --- Sprint 3: heron, mallard flock, ptarmigan (pure: the same meter, Brain, shared-alarm and flush rules the game uses) --------
namespace {
struct FlockBird {
    wildlife::DisturbanceState d;
    wildlife::BrainState b;
    float gap = 0.f;
    float flushT = -1.f;
    float fleeRun = 0.f;
};

// Six mallards 0..14 m apart in distance from a player who walks at them at 1.6 m/s and stops when the first one takes off.
// Returns the spread (s) between the first and last take-off, or -1 if any bird never took off.
float flockSpread(bool coupled, int* flushed, float* firstT) {
    using namespace wildlife;
    const BehaviourProfile& prof = profileFor("Mallard");
    SenseProfile sense = applyProfile(senseFor("Mallard"), prof);
    FlockBird bird[6];
    for (int i = 0; i < 6; i++) bird[i].gap = 70.f + 2.8f * float(i) * (i % 2 ? 1.f : -1.f) + 6.f * float(i) / 5.f;
    const float dt = 1.f / 30.f;
    float standT = -1.f, first = -1.f, last = -1.f;
    for (int step = 0; step < 30 * 400; step++) {
        float t = float(step) * dt;
        if (standT < 0.f)
            for (auto& b : bird) b.gap -= 1.6f * dt;
        float loud[6];
        for (int i = 0; i < 6; i++) { loud[i] = 0.f; for (int j = 0; j < 6; j++) if (j != i) loud[i] = std::max(loud[i], bird[j].d.level); }
        FlockBird snapshot[6];
        for (int i = 0; i < 6; i++) snapshot[i] = bird[i];
        for (int i = 0; i < 6; i++) {
            FlockBird& f = bird[i];
            if (coupled) f.d.level = sharedAlarmLevel(f.d.level, loud[i], prof.flockCoupling);
            Stimulus st;
            st.distance = std::max(f.gap, 1.f);
            st.playerSpeed = standT < 0.f ? 1.6f : 0.f;
            stepDisturbance(f.d, sense, st, dt);
            if (coupled && f.d.awareness != Awareness::Flee)
                for (int j = 0; j < 6; j++)
                    if (j != i && joinsFlush(f.b, snapshot[j].b)) { f.d.awareness = Awareness::Flee; f.d.level = std::max(f.d.level, sense.fleeAt + .01f); f.d.fleeTimer = sense.fleeSeconds; break; }
            BrainInput in;
            in.awareness = f.d.awareness; in.level = f.d.level; in.fleeRun = f.fleeRun; in.dt = dt;
            BrainOutput o = brainStep(f.b, prof, in);
            if (o.flightStarted) {
                f.flushT = t; f.fleeRun = 0.f;
                if (first < 0.f) { first = t; standT = 0.f; }
                last = t;
            }
            if (f.b.mode == BrainMode::Fleeing) f.fleeRun += 9.f * dt;
        }
        // Mid-step snapshots only matter within a step; once every bird has flushed there is nothing left to measure.
        bool all = true;
        for (auto& f : bird) if (f.flushT < 0.f) all = false;
        if (all) break;
        if (standT >= 0.f) standT += dt;
        if (standT > 60.f) break;   // a bird that has not flushed a minute after the first did is not going to
    }
    int n = 0;
    for (auto& f : bird) if (f.flushT >= 0.f) n++;
    if (flushed) *flushed = n;
    if (firstT) *firstT = first;
    return n == 6 ? last - first : -1.f;
}
}  // namespace

static void testFlyers() {
    using namespace wildlife;
    struct Sp { const char* id; SenseProfile s; };
    const Sp sp[] = {{"Heron", senseFor("Heron")}, {"Mallard", senseFor("Mallard")}, {"Ptarmigan", senseFor("Ptarmigan")}};
    struct Gt { const char* name; float v; bool crouch; };
    const Gt gaits[] = {{"walk", game::gait::perceivedSpeed(game::gait::kWalk), false}, {"crouch", game::gait::kCrouch, true}, {"sprint", game::gait::perceivedSpeed(game::gait::kSprint), false}};
    Approach res[3][3];
    for (int i = 0; i < 3; i++)
        for (int g = 0; g < 3; g++) {
            res[i][g] = runApproach(sp[i].id, sp[i].s, gaits[g].v, gaits[g].crouch);
            Approach again = runApproach(sp[i].id, sp[i].s, gaits[g].v, gaits[g].crouch);
            CHECK(again.hash == res[i][g].hash);                       // deterministic
            const Approach& a = res[i][g];
            printf("BEHAVIOUR %-12s %-6s alert@%5.1fm withdraw@%5.1fm flee@%5.1fm flight=%5.1fm peakSpeed=%4.1f m/s recovered after %5.1f s  modes=%s\n", sp[i].id, gaits[g].name, a.alertAt, a.withdrawAt, a.fleeAt, a.flightM, a.fleeSpeedSeen, a.recoverS, a.modes.c_str());
            CHECK(a.alertAt > 0.f);
            CHECK(a.recoverS >= 0.f && a.recoverS < 240.f);
            if (a.fled) CHECK(a.modes.find('F') != std::string::npos && a.modes.find('R') != std::string::npos);
            CHECK(a.modes.empty() || a.modes[0] == 'W' || a.modes[0] == 'F');
        }
    const Approach& heron = res[0][0], &mallard = res[1][0], &ptar = res[2][0];
    // Each bird's own character on the same walking approach.
    CHECK(heron.fled && heron.modes.rfind("WDF", 0) == 0);                   // the heron watches, then wades away, and flies only when pressed
    CHECK(mallard.fled && mallard.modes.rfind("WDF", 0) == 0);               // the mallard watches, swims off, and flushes when pressed
    CHECK(ptar.fled && ptar.modes.rfind("WDF", 0) == 0);                     // the ptarmigan freezes, creeps off, and bursts into flight only when very close
    CHECK(ptar.withdrawAt - ptar.fleeAt < 3.f);                              // the creep is short: it sits tight until the intruder is almost on it
    CHECK(res[2][1].fleeAt < 8.f);                                           // even crouched and slow, it goes up only at a few metres
    CHECK(ptar.fled && ptar.fleeAt < mallard.fleeAt && ptar.fleeAt < heron.fleeAt);   // the ptarmigan sits tightest: it goes up at the shortest range
    CHECK(heron.alertAt > mallard.alertAt && mallard.alertAt > ptar.alertAt);        // a heron notices from furthest, a ptarmigan from nearest
    CHECK(std::abs(heron.flightM - profileFor("Heron").escapeDistance) < 8.f);
    CHECK(std::abs(mallard.flightM - profileFor("Mallard").escapeDistance) < 8.f);
    CHECK(std::abs(ptar.flightM - profileFor("Ptarmigan").escapeDistance) < 8.f);
    CHECK(ptar.flightM < heron.flightM && ptar.flightM < mallard.flightM);   // and the ptarmigan flies the shortest way
    CHECK(profileFor("Mallard").flockAlarm && !profileFor("Heron").flockAlarm && !profileFor("Ptarmigan").flockAlarm);
    // Shared alarm: a bird counts its loudest mate at the coupling, never less than its own level.
    NEAR(sharedAlarmLevel(.3f, .8f, .85f), .68f, 1e-5f);
    NEAR(sharedAlarmLevel(.7f, .5f, .85f), .7f, 1e-5f);
    NEAR(sharedAlarmLevel(.4f, 1.f, 0.f), .4f, 1e-5f);
    {   // Flush rule: a mate that has just taken off pulls in birds still on the water, but not birds already flying or recovering.
        BrainState mate, calm, rec, flying;
        mate.mode = BrainMode::Fleeing; mate.timer = .5f;
        rec.mode = BrainMode::Recovering; flying.mode = BrainMode::Fleeing;
        CHECK(joinsFlush(calm, mate) && !joinsFlush(rec, mate) && !joinsFlush(flying, mate));
        mate.timer = 2.f;
        CHECK(!joinsFlush(calm, mate));
        mate.mode = BrainMode::Watching; mate.timer = .1f;
        CHECK(!joinsFlush(calm, mate));
    }
    // Flock coherence: coupled, six birds at different distances take off within a couple of seconds of each other; uncoupled, they straggle.
    int nC = 0, nU = 0;
    float firstC = 0, firstU = 0;
    float spreadC = flockSpread(true, &nC, &firstC), spreadU = flockSpread(false, &nU, &firstU);
    printf("FLOCK coupled: %d/6 flushed, first at %.1f s, spread %.2f s;  uncoupled: %d/6 flushed, first at %.1f s, spread %.2f s\n", nC, firstC, spreadC, nU, firstU, spreadU);
    CHECK(nC == 6 && spreadC >= 0.f && spreadC < 2.f);
    CHECK(nU < 6 || spreadU > 3.f * std::max(spreadC, .2f));
    CHECK(flockSpread(true, nullptr, nullptr) == spreadC);   // deterministic
}

// --- Safari sprint: detection (how close each species lets the photographer come) --------------------------------------------------
static void testDetection() {
    using namespace wildlife;
    const float walkV = game::gait::perceivedSpeed(game::gait::kWalk), runV = game::gait::perceivedSpeed(game::gait::kSprint), crouchV = game::gait::kCrouch;
    const char* highland[] = {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Fox", "MountainHare", "Heron", "Mallard", "Ptarmigan"};
    float prevCut = -1.f;
    std::set<int> distinctNotice;
    for (const char* id : highland) {
        const SenseProfile now = senseFor(id), before = senseBefore(id);
        const Approach a = runApproach(id, now, walkV, false), b = runApproach(id, before, walkV, false);
        const Approach ac = runApproach(id, now, crouchV, true), as = runApproach(id, now, runV, false);
        const float cutAlert = 1.f - a.alertAt / b.alertAt, cutFlee = 1.f - a.fleeAt / b.fleeAt;
        printf("DETECTION %-12s walk: alert %5.1f m (was %5.1f, %3.0f %% closer)  flee %5.1f m (was %5.1f, %3.0f %% closer)  crouch alert %5.1f m  run alert %5.1f m\n", id, a.alertAt, b.alertAt, cutAlert * 100.f, a.fleeAt, b.fleeAt, cutFlee * 100.f, ac.alertAt, as.alertAt);
        // You can come clearly closer than before: between a sixth and two thirds closer, in noticing and in bolting.
        CHECK(cutAlert > .15f && cutAlert < .65f);
        CHECK(a.fled && b.fled && cutFlee > .15f && cutFlee < .70f);
        // But the animal is not passive: it still notices you before contact, and still leaves before you touch it.
        CHECK(a.alertAt > 3.f && a.fleeAt > 1.5f && a.fleeAt < a.alertAt);
        CHECK(a.modes.find('F') != std::string::npos);
        // The gaits still order the reaction: crouching is noticed later than walking, running earlier than a crouch.
        CHECK(ac.alertAt < a.alertAt && ac.alertAt < as.alertAt + 1e-3f);
        // Each species has its own radius: the notice radii are all different.
        distinctNotice.insert(int(now.noticeRadius * 10.f));
        CHECK(now.noticeRadius < before.noticeRadius && now.fleeRadius < before.fleeRadius);
        (void)prevCut;
    }
    CHECK(distinctNotice.size() == 8);
    // Tuned separately: the red deer stay the most watchful large animals, the ptarmigan still sits tightest.
    CHECK(senseFor("RedDeerHind").noticeRadius > senseFor("RedDeerStag").noticeRadius && senseFor("RedDeerStag").noticeRadius > senseFor("RedDeerCalf").noticeRadius);
    CHECK(senseFor("Ptarmigan").noticeRadius < senseFor("MountainHare").noticeRadius && senseFor("MountainHare").noticeRadius < senseFor("Fox").noticeRadius);
    // Safari species: each has a profile of its own and reacts in its own way.
    CHECK(profileFor("Elephant").style == ReactionStyle::StandGround && profileFor("Zebra").style == ReactionStyle::HerdBolt);
    const Approach el = runApproach("Elephant", senseFor("Elephant"), walkV, false), ze = runApproach("Zebra", senseFor("Zebra"), walkV, false);
    printf("DETECTION Elephant     walk: alert %5.1f m  withdraw %5.1f m  flee %5.1f m  modes=%s\n", el.alertAt, el.withdrawAt, el.fleeAt, el.modes.c_str());
    printf("DETECTION Zebra        walk: alert %5.1f m  withdraw %5.1f m  flee %5.1f m  modes=%s\n", ze.alertAt, ze.withdrawAt, ze.fleeAt, ze.modes.c_str());
    for (const Approach* r : {&el, &ze}) {
        CHECK(r->alertAt > 8.f);                                  // every one of them notices you from a distance
        CHECK(r->fled || r->withdrew);                            // and every one of them eventually moves off if you keep coming
        CHECK(r->modes.rfind("W", 0) == 0);                       // always by watching first
    }
    CHECK(el.fleeAt < ze.fleeAt);                                 // the zebra is the nervous one; the elephant holds its ground longer
    CHECK(!el.fled || el.fleeAt < 20.f);                          // an elephant bolts only when very close
    // The elephant's fastest pace is a walk, the zebra's a gallop.
    CHECK(profileFor("Elephant").fleeSpeed < 6.f && profileFor("Zebra").fleeSpeed >= 10.f);
    CHECK(profileFor("Zebra").herdAlarm && profileFor("Elephant").herdAlarm);
    // The list of species is complete: ten, the eight Highland species first. The lion was removed (2026-11-17).
    CHECK(allSpeciesIds().size() == 10 && allSpeciesIds()[7] == "Ptarmigan" && allSpeciesIds()[9] == "Zebra");
    { const auto& ids = allSpeciesIds(); CHECK(std::find(ids.begin(), ids.end(), std::string("Lion")) == ids.end()); CHECK(&profileFor("Lion") == &profileFor("NoSuchSpecies")); }   // an unknown id gets the generic profile: no lion profile remains
    // Perceived speed: monotonic, continuous, and a walk or run is heard as it was before the speed-up.
    NEAR(game::gait::perceivedSpeed(game::gait::kWalk), game::gait::kWalkBefore, 1e-5f);
    NEAR(game::gait::perceivedSpeed(game::gait::kSprint), game::gait::kSprintBefore, 1e-5f);
    NEAR(game::gait::perceivedSpeed(game::gait::kCrouch), game::gait::kCrouch, 1e-6f);
    float last = -1.f;
    for (float v = 0.f; v < 9.f; v += .05f) { float p = game::gait::perceivedSpeed(v); CHECK(p >= last - 1e-6f); last = p; }
}

// --- Sprint 3: PNG metadata (pure) ------------------------------------------------------------------------------------
static std::vector<uint8_t> tinyPng() {
    using namespace photo;
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    auto be = [](std::vector<uint8_t>& v, uint32_t x) { v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16)); v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x)); };
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        be(png, uint32_t(data.size()));
        std::vector<uint8_t> body(type, type + 4);
        body.insert(body.end(), data.begin(), data.end());
        png.insert(png.end(), body.begin(), body.end());
        be(png, crc32(body.data(), body.size()));
    };
    std::vector<uint8_t> ihdr;
    be(ihdr, 1); be(ihdr, 1);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});   // 1x1, 8-bit RGB
    chunk("IHDR", ihdr);
    const uint8_t raw[4] = {0, 200, 100, 50};   // filter 0 + one RGB pixel
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    std::vector<uint8_t> z = {0x78, 0x01, 0x01, 0x04, 0x00, 0xFB, 0xFF, raw[0], raw[1], raw[2], raw[3]};
    be(z, (b << 16) | a);                       // zlib stored block + Adler-32
    chunk("IDAT", z);
    chunk("IEND", {});
    return png;
}

static void testPngMeta() {
    using namespace photo;
    const uint8_t nine[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(crc32(nine, 9) == 0xCBF43926u);   // the standard CRC-32 check value
    auto png = tinyPng();
    PngInfo base = inspectPng(png);
    CHECK(base.valid && base.width == 1 && base.height == 1 && base.bitDepth == 8 && base.colourType == 2 && base.text.empty());
    TextEntries e = {{"Software", "WILDLENS test"}, {"Wildlens:Aperture", "f/5.6"}, {"", "empty keyword is skipped"}, {std::string(80, 'k'), "too long"}, {"Wildlens:ShutterSpeed", "1/500 s"}};
    auto out = insertTextChunks(png, e);
    PngInfo info = inspectPng(out);
    CHECK(info.valid && info.width == 1 && info.height == 1);
    CHECK(info.text.size() == 3);
    CHECK(findText(info, "Software") == "WILDLENS test" && findText(info, "Wildlens:Aperture") == "f/5.6" && findText(info, "Wildlens:ShutterSpeed") == "1/500 s");
    CHECK(findText(info, "Missing").empty());
    CHECK(info.text[0].first == "Software" && info.text[2].first == "Wildlens:ShutterSpeed");   // file order = given order
    size_t expectedGrowth = (12 + 8 + 1 + 13) + (12 + 17 + 1 + 5) + (12 + 21 + 1 + 7);   // length + type + crc, keyword, NUL, value
    CHECK(out.size() == png.size() + expectedGrowth);
    // Existing structure is untouched: the original IDAT and IEND bytes are still there, unchanged and in order.
    CHECK(std::equal(png.begin() + 33, png.end(), out.end() - long(png.size() - 33)));
    // Corruption is detected: a flipped data byte, a truncated file, and non-PNG data.
    auto bad = out; bad[45] ^= 0x40;
    CHECK(!inspectPng(bad).valid);
    auto cut = out; cut.resize(cut.size() - 5);
    CHECK(!inspectPng(cut).valid);
    CHECK(!inspectPng(std::vector<uint8_t>{1, 2, 3}).valid);
    CHECK(insertTextChunks(std::vector<uint8_t>{1, 2, 3, 4}, e).empty());
    // No entries: unchanged.
    CHECK(insertTextChunks(png, {}) == png);
}

// The game has one fixed daylight. The sun must not move with time or weather; the weather presets must still differ.
static void testEnvironment() {
    using wl::world::Environment;
    Environment e;
    const glm::vec3 sun0 = e.sunDir, lux0 = e.sunLux;
    // Daylight: well above the horizon, strong, close to unit length, from the southern half of the sky (Scotland in September).
    CHECK(std::abs(glm::length(sun0) - 1.f) < 1e-4f);
    CHECK(e.sunElevationDeg() > 20.f && e.sunElevationDeg() < 60.f);
    CHECK(e.sunAzimuthDeg() > 90.f && e.sunAzimuthDeg() < 270.f);
    CHECK(sun0.z > 0.f);   // world -Z is north, so +Z is the southern half
    CHECK(lux0.x > 50000.f && lux0.y > 50000.f && lux0.z > 40000.f);
    CHECK(lux0.x >= lux0.z);   // the direct sun is a little warmer than white
    // Hours of simulated play do not move it (the old clock would have run into night).
    for (int i = 0; i < 3 * 3600 * 30; i++) e.update(1.f / 30.f);
    CHECK(e.sunDir == sun0 && e.sunLux == lux0);
    CHECK(e.time > 10000.0);
    // Every weather preset leaves the sun exactly where it was...
    for (int p = 0; p < Environment::kWeatherCount; p++) {
        e.setWeatherPreset(p);
        e.update(0.f);
        CHECK(e.sunDir == sun0 && e.sunLux == lux0);
    }
    // ...and an out-of-range preset is the clear one, not an undefined state.
    e.setWeatherPreset(-5);
    CHECK(e.cloudCover == .32f && e.rain == 0.f);
    e.setWeatherPreset(99);
    CHECK(e.cloudCover == .32f && e.rain == 0.f);
    // The weather itself still varies: clear, misty, overcast with showers.
    Environment clear, mist, wet;
    clear.setWeatherPreset(0); mist.setWeatherPreset(1); wet.setWeatherPreset(2);
    CHECK(clear.rain == 0.f && mist.rain == 0.f && wet.rain > .5f);
    CHECK(wet.cloudCover > clear.cloudCover && clear.cloudCover > mist.cloudCover);
    CHECK(mist.fogDensity > 10.f * clear.fogDensity);
    CHECK(wet.windStrength > clear.windStrength && clear.windStrength > mist.windStrength);
    CHECK(wet.wetness > mist.wetness && mist.wetness > clear.wetness);
    // Rain wets the ground over time; the sun is still unchanged.
    Environment shower;
    shower.setWeatherPreset(2);
    shower.wetness = 0.f;
    for (int i = 0; i < 30 * 120; i++) shower.update(1.f / 30.f);
    CHECK(shower.wetness > .9f && shower.sunDir == sun0);
    // Names: three distinct, non-empty, no time-of-day wording.
    for (int p = 0; p < Environment::kWeatherCount; p++) {
        std::string n = Environment::weatherName(p), note = Environment::weatherNote(p);
        CHECK(!n.empty() && !note.empty());
        for (const char* banned : {"evening", "dawn", "dusk", "night", "afternoon", "sunset", "sunrise"}) CHECK(n.find(banned) == std::string::npos);
        for (int q = p + 1; q < Environment::kWeatherCount; q++) CHECK(n != Environment::weatherName(q));
    }
    CHECK(std::string(Environment::weatherName(-1)) == Environment::weatherName(0));
}

// =================================================================================================================
// Safari sprint tests: sprinting, the three introduced species, wildlife audio, global mute, controls panel, finding wildlife.
// =================================================================================================================

// --- 1. Faster movement: the gait numbers the game uses -----------------------------------------------------------------
static void testGaits() {
    namespace gt = game::gait;
    // Walking is moderately faster than before, Shift + W clearly faster than a walk, and both exceed the old speeds.
    CHECK(gt::kWalk > gt::kWalkBefore * 1.3f && gt::kWalk < gt::kWalkBefore * 1.6f);
    CHECK(gt::kSprint > gt::kSprintBefore && gt::kSprint >= gt::kWalk * 2.f);
    CHECK(gt::kCrouch < gt::kRaised && gt::kRaised < gt::kWalk && gt::kWalk < gt::kSprint);
    // Which gait wins: crouching and the raised camera outrank the sprint key.
    NEAR(gt::maxSpeed(false, false, false), gt::kWalk, 1e-6f);
    NEAR(gt::maxSpeed(false, false, true), gt::kSprint, 1e-6f);
    NEAR(gt::maxSpeed(true, false, true), gt::kCrouch, 1e-6f);
    NEAR(gt::maxSpeed(false, true, true), gt::kRaised, 1e-6f);
    NEAR(gt::maxSpeed(true, true, true), gt::kCrouch, 1e-6f);
    // Collision safety: at every frame time from 240 fps down to the game's clamp of 10 fps, at sprint speed, no single collision step is longer than kMaxStepM.
    for (float dt = 1.f / 240.f; dt <= .1001f; dt *= 1.25f) {
        const float dist = gt::kSprint * dt;
        const int n = gt::subSteps(dist);
        CHECK(n >= 1 && n <= 8 && dist / float(n) <= gt::kMaxStepM + 1e-5f);
    }
    CHECK(gt::subSteps(gt::kWalk / 60.f) == 1);   // an ordinary walking frame is one step, exactly as before
    // Smooth: starting a sprint from rest, the velocity eases in; no frame changes it by more than 15 % of the target speed, and it arrives within half a second.
    float v = 0.f, worst = 0.f, t90 = -1.f;
    for (int i = 1; i <= 120; i++) {
        const float dt = 1.f / 60.f, nv = v + (gt::kSprint - v) * std::min(1.f, dt * gt::kAccel);
        worst = std::max(worst, std::abs(nv - v));
        v = nv;
        if (t90 < 0.f && v >= .9f * gt::kSprint) t90 = float(i) * dt;
    }
    CHECK(worst <= .15f * gt::kSprint && t90 > 0.f && t90 < .5f);
    // Step cadence stays that of a person (under 3.5 steps a second even at a run), the view bob stays small, the sprint fraction runs 0..1.
    CHECK(gt::kWalk / gt::stride(false, gt::kWalk) > 1.5f && gt::kSprint / gt::stride(false, gt::kSprint) < 3.5f);
    CHECK(gt::bobAmplitude(gt::kSprint) < .025f && gt::bobAmplitude(gt::kSprint) > gt::bobAmplitude(gt::kWalk));
    NEAR(gt::sprintFraction(gt::kWalk), 0.f, 1e-6f);
    NEAR(gt::sprintFraction(gt::kSprint), 1.f, 1e-6f);
    float last = 0.f;
    for (float s = 0.f; s <= gt::kSprint; s += .1f) { const float st = gt::stride(false, s); CHECK(st >= last - 1e-6f); last = st; }
}

// --- 2. The two introduced species: where they live and how they are meant to behave ------------------------------------
static void testSafariSpecies() {
    const auto& A = world::spawnAreas();
    const world::PointOfInterest* shore = nullptr;
    for (const auto& p : world::pointsOfInterest()) if (std::string(p.id) == "shore") shore = &p;
    CHECK(shore != nullptr);
    const glm::vec2 elephants(A.elephants.x, A.elephants.z), zebras(A.zebras.x, A.zebras.z);
    // Elephants "near the lake": a short walk from the loch's western shore. Zebras have habitat of their own, away from the elephants.
    if (shore) CHECK(glm::distance(elephants, glm::vec2(shore->x, shore->z)) < 220.f);
    CHECK(glm::distance(zebras, elephants) > 400.f);
    for (const auto* a : {&A.elephants, &A.zebras}) CHECK(world::Reserve::contains(glm::vec2(a->x, a->z), world::kSpawnInset));
    // Reachable on foot from the start in a sensible time at the new gaits: elephants a short walk, zebras within a couple of minutes at a run.
    const glm::vec2 start(-1152.f, 768.f);
    CHECK(glm::distance(start, elephants) / game::gait::kWalk < 150.f);
    CHECK(glm::distance(start, zebras) / game::gait::kSprint < 120.f);
    // Every species has a reaction profile of its own and the safari ones are distinct from the Highland ones.
    using namespace wildlife;
    CHECK(profileFor("Elephant").style == ReactionStyle::StandGround && profileFor("Zebra").style == ReactionStyle::HerdBolt);
    CHECK(profileFor("Elephant").fleeSpeed < profileFor("Zebra").fleeSpeed);
    const auto ids = allSpeciesIds();
    CHECK(ids.size() == 10);
    for (const char* id : {"Elephant", "Zebra"}) CHECK(std::find(ids.begin(), ids.end(), std::string(id)) != ids.end());
    for (const char* id : {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Fox", "MountainHare", "Heron", "Mallard", "Ptarmigan"}) CHECK(std::find(ids.begin(), ids.end(), std::string(id)) != ids.end());   // the originals are all still there
    // Each has a model, three skin textures and a map marker.
    for (const char* id : {"Elephant", "Zebra"}) {
        // The elephant is a cooked glTF, so its textures carry its source material's name; the zebra's are named by the generator.
        const std::string skin = std::string(id) == "Elephant" ? "Elephant_African_Elephant_Male_skin" : std::string(id) + "_skin";
        for (const std::string& f : {std::string("assets/models/") + id + ".wlm", "assets/tex/" + skin + "_c.wlt", "assets/tex/" + skin + "_n.wlt", "assets/tex/" + skin + "_o.wlt"}) {
            std::ifstream in(f, std::ios::binary);
            CHECK(bool(in));
            in.seekg(0, std::ios::end);
            CHECK(in.tellg() > 100000);
        }
        CHECK(std::string(game::speciesMark(id).speciesId) == id);
    }
    // The manifest lists them as original, approved work.
    std::vector<assets::ManifestEntry> m;
    std::string err;
    CHECK(assets::loadManifest("assets/manifest.csv", m, err));
    {   // The elephant is third-party work under CC BY 4.0 with the credit the licence asks for; the zebra is the project's own.
        const auto* el = assets::findEntry(m, "Elephant");
        CHECK(el != nullptr && el->status == "approved" && el->licence.find("CC BY 4.0") != std::string::npos && el->licence.find("AnimalAnimator.com") != std::string::npos && el->creator.find("AnimalAnimator.com") != std::string::npos);
        const auto* ze = assets::findEntry(m, "Zebra");
        CHECK(ze != nullptr && ze->status == "approved" && !ze->licence.empty());
        std::ifstream cr("assets/models/CREDITS.md");
        std::string credits((std::istreambuf_iterator<char>(cr)), std::istreambuf_iterator<char>());
        CHECK(credits.find("AnimalAnimator.com") != std::string::npos && credits.find("CC BY 4.0") != std::string::npos);
        std::ifstream lic("assets_src/animals/sources/AfricanElephantBull_LICENSE");
        CHECK(bool(lic));
    }
}

// --- 2b. The elephant and the zebra are real models, not placeholders: the cooked files themselves are checked --------------
static void testWildlifeModels() {
    auto texDims = [](const std::string& stem, uint32_t& w, uint32_t& h) {
        std::ifstream f("assets/tex/" + stem + ".wlt", std::ios::binary);
        fmt::TexHeader t;
        f.read(reinterpret_cast<char*>(&t), sizeof t);
        w = t.width; h = t.height;
        return bool(f) && t.magic == fmt::kTexMagic;
    };
    struct Want { const char* id; size_t minTris; size_t minJoints; float hMin, hMax; uint32_t baseMin, normalMin; };
    for (const Want& w : {Want{"Elephant", 60000, 100, 3.0f, 3.8f, 4096, 2048}, Want{"Zebra", 50000, 20, 1.5f, 1.95f, 2048, 1024}}) {
        fmt::Model m;
        std::string err;
        CHECK(fmt::loadModel(std::string("assets/models/") + w.id + ".wlm", m, &err));
        if (m.lods.empty()) continue;
        std::vector<size_t> tris;
        for (const auto& l : m.lods) { size_t n = 0; for (const auto& sm : l.subs) n += sm.indexCount / 3; tris.push_back(n); }
        CHECK(tris[0] >= w.minTris);                                          // a detailed mesh, not a primitive: tens of thousands of triangles
        CHECK(m.lods.size() >= 3 && tris[1] < tris[0] && tris[2] < tris[1]);   // and levels of detail that get lighter
        CHECK(m.joints.size() >= w.minJoints);                                // a proper skeleton
        std::set<std::string> clips;
        for (const auto& c : m.clips) { clips.insert(c.name); CHECK(c.frameCount >= 10 && c.frames.size() == size_t(c.frameCount) * m.joints.size()); }   // a gallop is a 13-frame loop
        for (const char* c : {"Idle", "Walk", "Run", "Eat"}) CHECK(clips.count(c) == 1);
        const float height = m.boundsMax.y - m.boundsMin.y;
        CHECK(height >= w.hMin && height <= w.hMax);                          // natural proportions: the real animal's size
        CHECK(m.boundsMin.y > -.05f && m.boundsMin.y < .05f);                 // standing on the ground
        bool skinOk = true;                                                   // every vertex is skinned with valid joints
        for (const auto& v : m.vertices) {
            const int sum = v.weights[0] + v.weights[1] + v.weights[2] + v.weights[3];
            skinOk &= sum == 255;
            for (int k = 0; k < 4; k++) if (v.weights[k]) skinOk &= v.joints[k] < m.joints.size();
        }
        CHECK(skinOk);
        CHECK(!m.materials.empty());
        if (!m.materials.empty()) {
            uint32_t bw = 0, bh = 0, nw = 0, nh = 0, ow = 0, oh = 0;
            CHECK(texDims(m.materials[0].base, bw, bh) && std::max(bw, bh) >= w.baseMin);       // detailed textures
            CHECK(texDims(m.materials[0].normal, nw, nh) && std::max(nw, nh) >= w.normalMin);   // with a normal map
            CHECK(texDims(m.materials[0].orm, ow, oh));
        }
    }
    {   // the elephant is the cooked anatomical model: its skeleton has the named trunk, ears and foot pads
        fmt::Model m;
        if (fmt::loadModel("assets/models/Elephant.wlm", m)) {
            std::set<std::string> names;
            for (const auto& j : m.joints) names.insert(j.name);
            CHECK(names.count("DEF-trunk_08") && names.count("DEF-ear_root.L") && names.count("DEF-pad_fore.L") && names.count("DEF-pad_hind.R"));
        }
    }
    {   // the zebra's skeleton is the one the gait code drives
        fmt::Model m;
        if (fmt::loadModel("assets/models/Zebra.wlm", m)) {
            std::set<std::string> names;
            for (const auto& j : m.joints) names.insert(j.name);
            for (const char* n : {"Hips", "Spine", "Chest", "Neck1", "Neck2", "Head", "Ear.L", "Ear.R", "UpperArm.L", "Forearm.R", "Paw.L", "Thigh.R", "Shin.L", "Foot.R", "Tail3"}) CHECK(names.count(n) == 1);
        }
    }
    CHECK(!std::ifstream("assets/models/Lion.wlm") && !std::ifstream("assets/tex/Lion_skin_c.wlt"));   // the lion is gone
}
// --- 5. Wildlife audio ----------------------------------------------------------------------------------------------
static void testAudioMath() {
    using namespace audio;
    // Loudness from distance: full inside the reference distance, falling smoothly, exactly zero at the audible limit and beyond.
    NEAR(distanceGain(2.f, 300.f, 6.f, 1.f), 1.f, 1e-6f);
    float last = 2.f;
    for (float d = 0.f; d <= 300.f; d += 1.f) { const float g = distanceGain(d, 300.f, 6.f, 1.f); CHECK(g <= last + 1e-6f && g >= 0.f && g <= 1.f); last = g; }
    CHECK(distanceGain(299.99f, 300.f, 6.f, 1.f) < .01f);
    CHECK(distanceGain(300.f, 300.f, 6.f, 1.f) == 0.f);
    CHECK(distanceGain(900.f, 300.f, 6.f, 1.f) == 0.f);
    CHECK(distanceGain(12.f, 300.f, 6.f, 1.f) > distanceGain(48.f, 300.f, 6.f, 1.f) * 3.f);   // clearly quieter at 4x the distance
    CHECK(std::abs(distanceGain(224.9f, 300.f, 6.f, 1.f) - distanceGain(225.1f, 300.f, 6.f, 1.f)) < .01f);   // no step where the final fade-out starts
    // Placement: a source on the listener's right gives a positive pan, left negative, ahead or behind about zero, at any facing.
    const glm::vec3 L(100.f, 0.f, 50.f);
    for (float yaw : {0.f, .7f, 2.f, -1.3f, 3.1f}) {
        const glm::vec3 fwd(std::sin(yaw), 0.f, std::cos(yaw)), right(-std::cos(yaw), 0.f, std::sin(yaw));
        CHECK(panFor(L, yaw, L + right * 30.f) > .9f);
        CHECK(panFor(L, yaw, L - right * 30.f) < -.9f);
        NEAR(panFor(L, yaw, L + fwd * 30.f), 0.f, .02f);
        NEAR(panFor(L, yaw, L - fwd * 30.f), 0.f, .02f);
        CHECK(std::abs(panFor(L, yaw, L + right * .3f)) < .2f);   // very close: does not jump from ear to ear
    }
    for (float p = -1.f; p <= 1.f; p += .1f) { float l, r; panGains(p, l, r); NEAR(l * l + r * r, 1.f, 1e-4f); }
    { float l, r; panGains(-1.f, l, r); CHECK(l > .99f && r < .01f); panGains(1.f, l, r); CHECK(r > .99f && l < .01f); }
    // Air: distance and blocked terrain dull a sound.
    CHECK(airLowpassCoef(10.f, 0.f, 44100.f) > airLowpassCoef(100.f, 0.f, 44100.f) && airLowpassCoef(100.f, 0.f, 44100.f) > airLowpassCoef(400.f, 0.f, 44100.f));
    CHECK(airLowpassCoef(100.f, 1.f, 44100.f) < airLowpassCoef(100.f, 0.f, 44100.f));
    NEAR(occlusionGain(0.f), 1.f, 1e-6f);
    CHECK(occlusionGain(1.f) < occlusionGain(.5f) && occlusionGain(1.f) > 0.f);
    NEAR(dbToGain(0.f), 1.f, 1e-6f); NEAR(dbToGain(-6.f), .5012f, 1e-3f); NEAR(semitonesToRate(12.f), 2.f, 1e-5f); NEAR(semitonesToRate(0.f), 1.f, 1e-6f);
    // The mute fade: a straight line over kMuteFadeSeconds that lands exactly on 0 or 1.
    float g = 1.f;
    int steps = 0;
    while (g > 0.f && steps < 100000) { const float ng = muteGainStep(g, true, .001f); CHECK(ng <= g); g = ng; steps++; }
    CHECK(g == 0.f && std::abs(float(steps) * .001f - kMuteFadeSeconds) < .003f);
    steps = 0;
    while (g < 1.f && steps < 100000) { g = muteGainStep(g, false, .001f); steps++; }
    CHECK(g == 1.f && std::abs(float(steps) * .001f - kMuteFadeSeconds) < .003f);
}

static std::vector<audio::ClipInfo> loadClipList() {
    std::ifstream f("assets/audio/clips.csv");
    std::stringstream ss;
    ss << f.rdbuf();
    std::vector<audio::ClipInfo> c;
    std::string err;
    CHECK(audio::parseClipsCsv(ss.str(), c, err));
    return c;
}

static void testWildlifeCalls() {
    using namespace audio;
    std::string err;
    std::vector<ClipInfo> bad;
    CHECK(!parseClipsCsv("h\na,b,call,f.wav,1.0,0.5\n", bad, err));          // wrong field count
    CHECK(!parseClipsCsv("h\na,b,roar,f.wav,1.0,0.5,-20\n", bad, err));      // unknown kind
    CHECK(!parseClipsCsv("h\na,b,call,f.wav,x,0.5,-20\n", bad, err));        // not a number
    CHECK(!parseClipsCsv("h\n", bad, err));                                   // no clips
    const auto clips = loadClipList();
    CHECK(clips.size() >= 27 && clips.size() <= 30);   // 28 after the lion's five were removed
    for (const ClipInfo& c : clips) CHECK(c.species != "Lion");
    std::map<std::string, int> perSpecies;
    std::set<std::string> ids;
    // Every clip is a readable recording of the stated length, audible and not clipped; ids are unique.
    for (const ClipInfo& c : clips) {
        CHECK(ids.insert(c.id).second);
        perSpecies[c.species]++;
        std::ifstream w("assets/audio/" + c.file, std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(w)), std::istreambuf_iterator<char>());
        Pcm pcm;
        std::string e;
        CHECK(!data.empty() && parseWav(data.data(), data.size(), pcm, &e));
        if (pcm.samples.empty()) continue;
        float peak = 0.f;
        bool finite = true;
        for (float s : pcm.samples) { peak = std::max(peak, std::abs(s)); finite &= std::isfinite(s); }
        CHECK(finite && peak > .1f && peak < 1.f);
        NEAR(float(pcm.samples.size()) / float(pcm.rate), c.seconds, .06f);
        CHECK(pcm.rate >= 22050);
    }
    // Species with sounds have several recordings (so the same call is not repeated), the hind, calf and hare none.
    const char* calling[] = {"RedDeerStag", "Fox", "Heron", "Mallard", "Ptarmigan", "Elephant", "Zebra"};
    for (const char* sp : calling) { CHECK(perSpecies[sp] >= 2); CHECK(callProfileFor(sp).calls); }
    for (const char* sp : {"RedDeerHind", "RedDeerCalf", "MountainHare"}) { CHECK(perSpecies[sp] == 0); CHECK(!callProfileFor(sp).calls); }
    CHECK(perSpecies["Elephant"] >= 5 && perSpecies["Lion"] == 0);   // the lion recordings were removed with the lion (2026-11-17)
    for (const char* sp : calling) {
        const CallProfile& p = callProfileFor(sp);
        CHECK(p.range > 30.f && p.audibleRange > p.range && p.minGap > 2.f && p.maxGap > p.minGap && p.refDist >= 2.f);
    }
    CHECK(callProfileFor("Elephant").audibleRange > callProfileFor("Fox").audibleRange);   // a trumpet carries further than a fox's bark
    CHECK(!callProfileFor("Lion").calls);                                                   // no lion profile remains
    // Clip choice: the right species, the right kind where there is one, never the clip just used.
    const int alarm = selectClip(clips, "Elephant", CallKind::Alarm, .3f, -1);
    CHECK(alarm >= 0 && clips[size_t(alarm)].species == "Elephant" && clips[size_t(alarm)].kind == CallKind::Alarm);
    CHECK(selectClip(clips, "MountainHare", CallKind::Call, .5f, -1) == -1);
    std::set<int> seen;
    for (float pick = 0.f; pick < 1.f; pick += .05f) seen.insert(selectClip(clips, "Elephant", CallKind::Call, pick, -1));
    CHECK(seen.size() >= 3);
    for (int avoid : seen) for (float pick = 0.f; pick < 1.f; pick += .1f) CHECK(selectClip(clips, "Elephant", CallKind::Call, pick, avoid) != avoid);
    // Triggering by proximity. An animal out of range is silent for ten minutes; in range it speaks soon after you arrive and then at its own pace.
    for (const char* sp : {"RedDeerStag", "Elephant", "Zebra", "Fox"}) {
        const CallProfile& p = callProfileFor(sp);
        CallScheduler farS(11, p), between(12, p), nearS(13, p);
        int nFar = 0, nBetween = 0, nNear = 0;
        float firstNear = -1.f, t = 0.f;
        std::vector<float> times;
        for (int i = 0; i < 6000; i++, t += .1f) {
            nFar += farS.update(.1f, p.audibleRange + 40.f, 0).call;
            nBetween += between.update(.1f, (p.range + p.audibleRange) * .5f, 0).call;   // audible but outside the calling range: no calm calls
            if (nearS.update(.1f, p.range * .5f, 0).call) { nNear++; times.push_back(t); if (firstNear < 0.f) firstNear = t; }
        }
        CHECK(nFar == 0 && nBetween == 0);
        CHECK(firstNear > 0.f && firstNear < 3.6f);
        CHECK(nNear >= int(600.f / p.maxGap) - 1 && nNear <= int(600.f / p.minGap) + 2);
        for (size_t i = 1; i < times.size(); i++) CHECK(times[i] - times[i - 1] >= p.minGap - .2f && times[i] - times[i - 1] <= p.maxGap + .2f);
    }
    { CallScheduler s(5, callProfileFor("MountainHare")); int n = 0; for (int i = 0; i < 3000; i++) n += s.update(.1f, 5.f, i % 50 > 40 ? 2 : 0).call; CHECK(n == 0); }   // no recording: never calls, even when it bolts
    // Noticing and bolting can make a call at that moment (a profile that always does, for a certain test), and it is the right kind.
    {
        CallProfile p = callProfileFor("Zebra");
        p.alertChance = 1.f; p.alarmChance = 1.f;
        CallScheduler s(3, p);
        const CallDecision a = s.update(7.f, 60.f, 1);
        CHECK(a.call && a.kind == CallKind::Alert);
        const CallDecision b = s.update(4.f, 60.f, 2);
        CHECK(b.call && b.kind == CallKind::Alarm);
        CHECK(!s.update(.1f, 60.f, 2).call);                         // staying alarmed is not a new event
        CallScheduler quiet(4, p);
        quiet.update(.1f, p.audibleRange + 10.f, 0);
        CHECK(!quiet.update(7.f, p.audibleRange + 10.f, 2).call);   // too far to be heard: nothing is played
    }
    // The same seed gives the same sequence (so scripted runs repeat), a different seed does not.
    { CallScheduler a(9, callProfileFor("Elephant")), b(9, callProfileFor("Elephant")), c(10, callProfileFor("Elephant")); int diff = 0; for (int i = 0; i < 4000; i++) { const auto x = a.update(.1f, 50.f, 0), y = b.update(.1f, 50.f, 0), z = c.update(.1f, 50.f, 0); CHECK(x.call == y.call && x.pick == y.pick); diff += (x.call != z.call); } CHECK(diff > 0); }
    // Variation: the pitch of repeated calls differs.
    { CallScheduler s(21, callProfileFor("Zebra")); std::set<int> pitches; for (int i = 0; i < 20000; i++) { const auto d = s.update(.1f, 40.f, 0); if (d.call) pitches.insert(int(d.pitchSt * 100.f)); } CHECK(pitches.size() >= 10); }
}

static float rms(const std::vector<float>& v, size_t ch, size_t from, size_t to) {
    double s = 0.0;
    for (size_t i = from; i < to; i++) s += double(v[i * 2 + ch]) * v[i * 2 + ch];
    return float(std::sqrt(s / double(std::max<size_t>(1, to - from))));
}
static float maxAbs(const std::vector<float>& v, size_t from, size_t to) {
    float m = 0.f;
    for (size_t i = from * 2; i < to * 2; i++) m = std::max(m, std::abs(v[i]));
    return m;
}
static std::vector<float> renderFor(audio::Audio& a, float seconds) {
    const size_t frames = size_t(seconds * 44100.f);
    std::vector<float> out(frames * 2);
    for (size_t done = 0; done < frames;) { const size_t n = std::min<size_t>(1500, frames - done); a.render(out.data() + done * 2, unsigned(n)); done += n; }
    return out;
}
static void silenceAmbience(audio::Audio& a) { a.state.wind = 0.f; a.state.rain = 0.f; a.state.water = 0.f; a.state.rustle = 0.f; }

static void testMixerAndMute() {
    using namespace audio;
    Audio a;
    CHECK(a.initOffline("assets/audio") && a.offline() && !a.ok() && a.active());
    CHECK(a.clips().size() >= 27);
    const int stag = a.findClip("stag_roar_1"), eleph = a.findClip("elephant_rumble_1");
    CHECK(stag >= 0 && eleph >= 0 && a.findClip("lion_roar_1") == -1 && a.findClip("no_such_clip") == -1);
    silenceAmbience(a);
    a.setListener(glm::vec3(0.f), 0.f);
    auto play = [&](int clip, glm::vec3 pos, float maxDist = 330.f, float pitch = 0.f) { ClipPlay p; p.clip = clip; p.pos = pos; p.maxDist = maxDist; p.refDist = 6.f; p.rolloff = 1.f; p.pitchSt = pitch; return a.playClip(p); };
    // Nothing playing and no ambience: exact silence.
    { const auto o = renderFor(a, .2f); CHECK(maxAbs(o, 0, o.size() / 2) == 0.f); }
    // Distance: close is louder than far, and beyond the audible range there is no sound at all.
    auto level = [&](glm::vec3 pos) { play(stag, pos); auto o = renderFor(a, 1.0f); const float r = rms(o, 0, 0, o.size() / 2) + rms(o, 1, 0, o.size() / 2); renderFor(a, 2.f); return r; };
    const float rNear = level(glm::vec3(0, 0, 12)), rMid = level(glm::vec3(0, 0, 80)), rFar = level(glm::vec3(0, 0, 200));
    float rOut = 1.f;
    { play(stag, glm::vec3(0, 0, 400)); auto o = renderFor(a, 1.0f); rOut = maxAbs(o, 0, o.size() / 2); renderFor(a, 2.f); }
    printf("MIXER stag_roar_1 level at 12 m %.4f, 80 m %.4f, 200 m %.4f, 400 m (beyond its 330 m range) %.6f\n", rNear, rMid, rFar, rOut);
    CHECK(rNear > rMid * 2.f && rMid > rFar * 1.5f && rFar > 0.f && rOut == 0.f);
    // Stereo placement follows the animal: on the right, the right channel dominates; on the left, the left; moving across swaps them.
    { play(stag, glm::vec3(-40, 0, 5)); auto o = renderFor(a, 1.2f); CHECK(rms(o, 1, 0, o.size() / 2) > rms(o, 0, 0, o.size() / 2) * 2.f); renderFor(a, 3.f); }   // yaw 0 faces +Z, its right is -X
    { play(stag, glm::vec3(40, 0, 5)); auto o = renderFor(a, 1.2f); CHECK(rms(o, 0, 0, o.size() / 2) > rms(o, 1, 0, o.size() / 2) * 2.f); renderFor(a, 3.f); }
    { ClipHandle h = play(stag, glm::vec3(40, 0, 5)); renderFor(a, .6f); a.moveClip(h, glm::vec3(-40, 0, 5), 0.f); renderFor(a, .1f);
      auto o = renderFor(a, .8f); CHECK(rms(o, 1, 0, o.size() / 2) > rms(o, 0, 0, o.size() / 2) * 1.5f); renderFor(a, 3.f); }
    // The listener turning round: the same source swaps sides.
    { a.setListener(glm::vec3(0.f), 3.14159f); play(stag, glm::vec3(40, 0, 5)); auto o = renderFor(a, 1.2f); CHECK(rms(o, 1, 0, o.size() / 2) > rms(o, 0, 0, o.size() / 2) * 2.f); renderFor(a, 3.f); a.setListener(glm::vec3(0.f), 0.f); }
    // Terrain in the way takes the top off and lowers the level.
    { play(eleph, glm::vec3(0, 0, 60)); auto o = renderFor(a, 1.5f); const float clear = rms(o, 0, 0, o.size() / 2); renderFor(a, 3.f);
      ClipPlay p; p.clip = eleph; p.pos = glm::vec3(0, 0, 60); p.maxDist = 330.f; p.refDist = 6.f; p.rolloff = 1.f; p.occlusion = 1.f; a.playClip(p); o = renderFor(a, 1.5f); const float blocked = rms(o, 0, 0, o.size() / 2); renderFor(a, 3.f);
      CHECK(blocked < clear * .75f && blocked > 0.f); }
    // Pitch variation: +12 semitones plays the same recording in half the time.
    { auto timeToEnd = [&](float pitch) { ClipHandle h = play(stag, glm::vec3(0, 0, 10), 330.f, pitch); float t = 0.f; while (a.clipPlaying(h) && t < 6.f) { renderFor(a, .02f); t += .02f; } return t; };
      const float t0 = timeToEnd(0.f), t12 = timeToEnd(12.f);
      printf("MIXER stag_roar_1 plays for %.2f s at 0 st and %.2f s at +12 st\n", t0, t12);
      CHECK(t0 > 1.6f && t0 < 2.1f && t12 > t0 * .45f && t12 < t0 * .55f); }
    // Voices are limited, and are freed when the clips end.
    { std::vector<ClipHandle> hs; for (int i = 0; i < kClipVoices; i++) hs.push_back(play(stag, glm::vec3(0, 0, 20 + float(i))));
      bool allValid = true; for (auto& h : hs) allValid &= h.valid();
      CHECK(allValid && !play(stag, glm::vec3(0, 0, 50)).valid() && a.activeClipVoices() == kClipVoices);
      renderFor(a, 4.f); CHECK(a.activeClipVoices() == 0 && play(stag, glm::vec3(0, 0, 50)).valid()); renderFor(a, 4.f); }

    // ---- 6. Global mute ----
    // Wildlife only.
    { a.setMuted(false); play(stag, glm::vec3(0, 0, 8)); renderFor(a, .3f); float pre, out; a.readPeaks(pre, out);
      CHECK(pre > .02f && out > .02f);
      a.setMuted(true); auto o = renderFor(a, .3f); a.readPeaks(pre, out);
      const size_t n = o.size() / 2; CHECK(maxAbs(o, n - 4000, n) == 0.f);              // after the fade: exact silence
      CHECK(pre > .02f && out < pre);                                                     // the mix itself kept running underneath
      CHECK(a.state.muteGain.load() == 0.f && a.muted());
      renderFor(a, 4.f); a.readPeaks(pre, out); }
    // Environmental sounds only (wind, rain, water, rustle), at the loud end of what the game sets.
    { a.setMuted(false); a.state.wind = .8f; a.state.rain = 1.f; a.state.water = .5f; a.state.rustle = 1.f;
      auto o = renderFor(a, .5f); CHECK(maxAbs(o, 0, o.size() / 2) > .03f);
      a.setMuted(true); o = renderFor(a, .4f); { const size_t n = o.size() / 2; CHECK(maxAbs(o, n - 4000, n) == 0.f); }
      o = renderFor(a, 2.f); CHECK(maxAbs(o, 0, o.size() / 2) == 0.f);                    // two further seconds: still nothing
      a.state.wind = 1.f; a.state.rain = 1.f; o = renderFor(a, .5f); CHECK(maxAbs(o, 0, o.size() / 2) == 0.f);   // whatever the weather does
      silenceAmbience(a); }
    // Player sounds: footsteps, the shutter, the AF beep, the review click.
    { for (Oneshot k : {Oneshot::Footstep, Oneshot::Shutter, Oneshot::Mirror, Oneshot::AfBeep, Oneshot::ReviewClick}) {
          a.setMuted(false); renderFor(a, .3f); a.play(k, 1.f, 0.f); auto o = renderFor(a, .25f); CHECK(maxAbs(o, 0, o.size() / 2) > .01f);   // audible when not muted
          a.setMuted(true); renderFor(a, .3f); a.play(k, 1.f, 0.f); o = renderFor(a, .25f); CHECK(maxAbs(o, 0, o.size() / 2) == 0.f);        // silent when muted
      } }
    // Everything at once, then mute; a call that starts while muted is silent; unmute and sound comes back.
    { a.setMuted(false); renderFor(a, .3f); a.state.wind = .6f; a.state.rain = .6f; play(stag, glm::vec3(0, 0, 10)); play(eleph, glm::vec3(10, 0, 0)); a.play(Oneshot::Footstep, 1.f, 0.f);
      auto o = renderFor(a, .3f); CHECK(maxAbs(o, 0, o.size() / 2) > .05f);
      a.toggleMute(); CHECK(a.muted()); o = renderFor(a, .3f); { const size_t n = o.size() / 2; CHECK(maxAbs(o, n - 3000, n) == 0.f); }
      play(eleph, glm::vec3(0, 0, 5)); o = renderFor(a, .5f); CHECK(maxAbs(o, 0, o.size() / 2) == 0.f);
      a.toggleMute(); CHECK(!a.muted()); o = renderFor(a, .4f); { const size_t n = o.size() / 2; CHECK(maxAbs(o, n - 3000, n) > .02f); }
      CHECK(a.state.muteGain.load() == 1.f); silenceAmbience(a); renderFor(a, 6.f); }
    // The fade is short and click-free: while the gain ramps down, the output never jumps from one sample to the next.
    { a.setMuted(false); a.state.wind = .6f; renderFor(a, .5f);
      a.setMuted(true); auto o = renderFor(a, .25f); float worstStep = 0.f; for (size_t i = 1; i < o.size() / 2; i++) worstStep = std::max(worstStep, std::abs(o[i * 2] - o[(i - 1) * 2]));
      CHECK(worstStep < .05f); silenceAmbience(a); }
    a.shutdown();
}

// --- 7. The Controls / Help panel and the keys behind it ---------------------------------------------------------------
static void testControls() {
    using game::keyText;
    const auto& B = bindings();
    // Every action has at least one binding and a place in the panel; no key is bound to two actions.
    for (int i = 0; i < int(Action::Count); i++) {
        CHECK(!keysFor(Action(i)).empty());
        CHECK(game::hasControlEntry(Action(i)));
    }
    std::set<std::pair<int, bool>> used;
    for (const Binding& b : B) CHECK(used.insert({b.key, b.mouse}).second);
    // The panel lists each action once (an action with two keys shows both in one row), and every row has a description.
    std::set<int> rows;
    for (const auto& e : game::controlEntries()) { CHECK(rows.insert(int(e.action)).second); CHECK(e.what && e.what[0]); }
    CHECK(int(rows.size()) == int(Action::Count));
    // The keys the brief asks for.
    CHECK(keyText(Action::MoveForward) == "W" && keyText(Action::MoveBack) == "S" && keyText(Action::MoveLeft) == "A" && keyText(Action::MoveRight) == "D");
    CHECK(keyText(Action::Sprint) == "Shift" && keyText(Action::Crouch) == "Ctrl / C");
    CHECK(keyText(Action::RaiseCamera) == "Right mouse button" && keyText(Action::ShutterFull) == "Left mouse button");
    CHECK(keyText(Action::ZoomIn) == "E" && keyText(Action::ZoomOut) == "Q");
    CHECK(keyText(Action::Focus) == "F" && keyText(Action::OpenMap) == "M" && keyText(Action::TrackNext) == "T" && keyText(Action::TrackNearest) == "G" && keyText(Action::MinimapMode) == "N");
    CHECK(keyText(Action::ToggleMute) == "K" && keyText(Action::ShowControls) == "H / F1");
    // The mouse wheel is listed as a way to zoom, and mouse look under the camera entry.
    for (const auto& e : game::controlEntries()) { if (e.action == Action::ZoomIn) CHECK(std::string(e.also).find("wheel") != std::string::npos); if (e.action == Action::RaiseCamera) CHECK(std::string(e.also).find("look") != std::string::npos); }
    // Groups: movement, camera (zoom), focus, photography, map and tracking, sound are all there.
    std::map<game::ControlGroup, int> perGroup;
    for (const auto& e : game::controlEntries()) perGroup[e.group]++;
    CHECK(perGroup[game::ControlGroup::Movement] >= 6 && perGroup[game::ControlGroup::Camera] >= 4 && perGroup[game::ControlGroup::Focus] >= 3 && perGroup[game::ControlGroup::Photography] >= 3 && perGroup[game::ControlGroup::Navigation] >= 4 && perGroup[game::ControlGroup::Interface] >= 4);
    for (auto g : {game::ControlGroup::Movement, game::ControlGroup::Camera, game::ControlGroup::Focus, game::ControlGroup::Exposure, game::ControlGroup::Photography, game::ControlGroup::Navigation, game::ControlGroup::Interface}) CHECK(std::string(game::controlGroupName(g)).size() > 3);
    // The footer legend is made from the same table.
    const std::string legend = game::fieldLegend();
    for (const char* part : {"Shift+W sprint", "Ctrl / C crouch", "M map", "G nearest", "K sound", "H / F1 controls", "Esc pause"}) CHECK(legend.find(part) != std::string::npos);
    // Nothing the player could do before has moved: every binding of the previous build is still bound to the same action (GLFW key numbers).
    struct Old { Action a; int key; bool mouse; };
    const Old before[] = {
        {Action::MoveForward, 87, false}, {Action::MoveBack, 83, false}, {Action::MoveLeft, 65, false}, {Action::MoveRight, 68, false}, {Action::Sprint, 340, false}, {Action::Crouch, 341, false}, {Action::Crouch, 67, false},
        {Action::RaiseCamera, 1, true}, {Action::Focus, 70, false}, {Action::ShutterFull, 0, true}, {Action::LensNext, 76, false}, {Action::ZoomIn, 69, false}, {Action::ZoomOut, 81, false},
        {Action::ShutterFaster, 265, false}, {Action::ShutterSlower, 264, false}, {Action::ApertureNarrower, 262, false}, {Action::ApertureWider, 263, false}, {Action::IsoUp, 266, false}, {Action::IsoDown, 267, false},
        {Action::ExposureCompUp, 61, false}, {Action::ExposureCompDown, 45, false}, {Action::WbUp, 93, false}, {Action::WbDown, 91, false}, {Action::ModeCycle, 88, false},
        {Action::ManualFocusNear, 44, false}, {Action::ManualFocusFar, 46, false}, {Action::ToggleClipWarning, 90, false}, {Action::OpenReview, 258, false}, {Action::OpenJournal, 74, false}, {Action::Pause, 256, false},
        {Action::ToggleDebug, 292, false}, {Action::EndExpedition, 299, false}, {Action::OpenMap, 77, false}, {Action::TrackNext, 84, false}, {Action::MinimapMode, 78, false}, {Action::PhotoSize, 82, false}};
    for (const Old& o : before) { bool found = false; for (const Binding& b : B) found |= b.action == o.a && b.key == o.key && b.mouse == o.mouse; CHECK(found); }
    // The autofocus mode (V) and autofocus point (B) keys were removed with autofocus (2026-11-17): they are bound to nothing now.
    for (int k : {86, 66}) { bool bound = false; for (const Binding& b : B) bound |= b.key == k && !b.mouse; CHECK(!bound); }
    CHECK(keyLabel(key::Escape, false) == "Esc" && keyLabel(key::PageUp, false) == "Page Up" && keyLabel(key::MouseRight, true) == "Right mouse button");
}

// --- 8. Focus: manual, one shot (F). There is no autofocus, no target lock and no tracking ---------------------------------
static void testFocus() {
    using namespace photo;
    const float dt = 1.f / 30.f;
    auto frame = [&](CameraRig& r, float probed, Action a = Action::Count, float scroll = 0.f, bool held = false) {
        Input in{};
        if (a != Action::Count) { in.pressed[int(a)] = !held; in.down[int(a)] = true; }
        in.scroll = scroll;
        r.update(in, dt, 12.f, probed, false);
    };
    auto raised = [&](CameraRig& r) { frame(r, 1e6f, Action::RaiseCamera); for (int i = 0; i < 30; i++) frame(r, 1e6f); CHECK(r.raised && r.raiseAnim > .95f); };

    // The reticle is the centre of the frame, and there is no autofocus mode left to choose.
    { CameraRig r; CHECK(r.reticleUv() == glm::vec2(.5f, .5f)); }

    // 1. Nothing focuses by itself. Whatever passes under the reticle, however long, the focus distance does not move.
    {
        CameraRig r; r.setLens(1); r.s.focal = 300.f; r.focusM = 30.f; raised(r);
        const float seen[] = {10.f, 45.f, 200.f, 1e6f, 3.f, 80.f};
        for (int i = 0; i < 300; i++) frame(r, seen[i % 6]);
        CHECK(r.focusM == 30.f && r.focus == FocusState::Idle);
        // ...not even the shutter button, held or pressed, focuses.
        for (int i = 0; i < 20; i++) frame(r, 45.f, Action::ShutterFull);
        CHECK(r.focusM == 30.f && r.focus == FocusState::Idle);
        frame(r, 45.f, Action::ShutterFull); CHECK(r.shutterReleaseEvent);   // it still takes the picture
    }
    // 2. F measures once; the lens drives there smoothly, without overshoot, and stops.
    {
        CameraRig r; r.setLens(1); r.s.focal = 300.f; r.focusM = 30.f; raised(r);
        frame(r, 45.f, Action::Focus);
        CHECK(r.focus == FocusState::Hunting && r.focusTargetM == 45.f);
        float last = r.focusM; bool monotonic = true, overshoot = false; int frames = 0;
        while (r.focus == FocusState::Hunting && frames < 600) { frame(r, 45.f); monotonic &= r.focusM >= last - 1e-5f; overshoot |= r.focusM > 45.f + 1e-4f; last = r.focusM; frames++; }
        CHECK(r.focus == FocusState::Locked && r.focusM == 45.f && monotonic && !overshoot);
        CHECK(frames > 2 && frames < 60);   // a visible pull, a fraction of a second to about a second: not instant, not sluggish
        // 3. Stable. The subject walks off, the camera swings to the sky and to a rock a few metres away: the focus stays where F put it.
        const float after[] = {120.f, 8.f, 1e6f, 2.f, 45.f, 300.f};
        for (int i = 0; i < 450; i++) frame(r, after[i % 6]);
        CHECK(r.focusM == 45.f && r.focus == FocusState::Locked);
        // 4. Zooming never changes the focus distance, and the subject at that distance stays sharp at every focal length.
        const float f0 = r.s.focal;
        for (int i = 0; i < 120; i++) frame(r, 45.f, Action::ZoomIn, 0.f, true);
        CHECK(r.s.focal > f0 * 1.2f && r.focusM == 45.f);
        for (int i = 0; i < 10; i++) frame(r, 45.f, Action::Count, 1.f);
        CHECK(r.focusM == 45.f);
        for (float focal : {100.f, 150.f, 250.f, 400.f}) {
            CHECK(cocMm(focal, 5.6f, r.focusM, 45.f) < 1e-4f);                 // the focused subject: no blur at any focal length
            CHECK(cocMm(focal, 5.6f, r.focusM, 400.f) > kCocLimitMm * .6f || focal < 150.f);   // a distant background is blurred at the long end
        }
        for (int i = 0; i < 240; i++) frame(r, 45.f, Action::ZoomOut, 0.f, true);
        CHECK(r.s.focal <= 100.001f && r.focusM == 45.f);
        // Longer lenses give a shallower depth of field, with the same focus distance.
        const DofRange wide = depthOfField(100.f, 5.6f, 45.f), tele = depthOfField(400.f, 5.6f, 45.f);
        CHECK((tele.farM - tele.nearM) < (wide.farM - wide.nearM) * .5f);
        // Lowering and raising the camera keeps the distance too.
        frame(r, 1e6f, Action::RaiseCamera); CHECK(!r.raised && r.focusM == 45.f);
        raised(r); CHECK(r.focusM == 45.f);
        // 5. F again re-focuses, once more at the new distance: 12 m now.
        frame(r, 12.f, Action::Focus);
        for (int i = 0; i < 400 && r.focus == FocusState::Hunting; i++) frame(r, 12.f);
        CHECK(r.focus == FocusState::Locked && r.focusM == 12.f);
        // 6. F on the sky does nothing to the focus; so does F on something nearer than the lens can focus.
        frame(r, 1e6f, Action::Focus);
        CHECK(r.focus == FocusState::Failed && r.focusM == 12.f && !r.focusTooClose);
        for (int i = 0; i < int(kFocusFailSeconds / dt) + 3; i++) frame(r, 1e6f);
        CHECK(r.focus == FocusState::Idle && r.focusM == 12.f);
        frame(r, r.lens().minFocusM * .5f, Action::Focus);
        CHECK(r.focus == FocusState::Failed && r.focusTooClose && r.focusM == 12.f);
        // 7. The focus ring (fine focus) moves it by hand, never beyond what the lens allows.
        for (int i = 0; i < 60; i++) frame(r, 30.f, Action::ManualFocusNear, 0.f, true);
        CHECK(r.focusM < 12.f && r.focus == FocusState::Idle);
        for (int i = 0; i < 6000; i++) frame(r, 30.f, Action::ManualFocusNear, 0.f, true);
        CHECK(std::abs(r.focusM - r.lens().minFocusM) < .01f);
        for (int i = 0; i < 6000; i++) frame(r, 30.f, Action::ManualFocusFar, 0.f, true);
        CHECK(r.focusM > 1900.f);
    }
    // 8. F does nothing with the camera down, or in the instant after it is raised (before the frame is up and the depth read is current).
    {
        CameraRig r; r.setLens(1); r.focusM = 30.f;
        frame(r, 45.f, Action::Focus);
        CHECK(r.focusM == 30.f && r.focus == FocusState::Idle && !r.raised);
        frame(r, 1e6f, Action::RaiseCamera); frame(r, 45.f, Action::Focus);
        CHECK(r.raised && r.raiseAnim < .6f && r.focusM == 30.f && r.focus == FocusState::Idle);
    }
    // 9. Changing lens leaves the focus alone except where the new lens cannot focus that near.
    {
        CameraRig r; r.setLens(1); r.focusM = 2.f; raised(r);
        r.setLens(2);
        CHECK(r.focusM >= r.lens().minFocusM - 1e-4f && r.lens().minFocusM > 4.f);
        r.focusM = 60.f; r.setLens(1); CHECK(r.focusM == 60.f);
    }
    // 10. The one-shot function on its own: what the lens does for a measured distance.
    {
        CameraRig r; r.setLens(1);
        CHECK(r.focusOnce(25.f) && r.focusTargetM == 25.f && r.focus == FocusState::Hunting);
        CHECK(!r.focusOnce(1e6f) && r.focus == FocusState::Failed);
        CHECK(!r.focusOnce(std::nanf("")) && r.focus == FocusState::Failed);
        CHECK(!r.focusOnce(.1f) && r.focusTooClose);
    }
}

// --- 4. Finding animals: markers, the nearby list, G ------------------------------------------------------------------------
static void testNearby() {
    using namespace game;
    // Every species has its own marker: distinct letters and colours, and the letter and the fill both read.
    std::set<char> letters; std::set<uint32_t> fills;
    for (const SpeciesMark& m : allSpeciesMarks()) {
        letters.insert(m.letter); fills.insert(m.rgb);
        CHECK(contrastRatio(m.rgb, m.textRgb) >= 6.f);          // the letter on its fill: above WCAG AA (4.5)
        CHECK(contrastRatio(m.rgb, 0x080806) >= 5.f);           // the fill against the dark ring (WCAG asks 3:1 for graphics)
        CHECK(speciesMark(m.speciesId).letter == m.letter);
    }
    CHECK(letters.size() == 10 - 2 && allSpeciesMarks().size() == 10);   // the three red deer share one letter
    CHECK(fills.size() == 8);                                  // eight colours for eight kinds of animal (the three red deer share one)
    CHECK(speciesMark("Elephant").shape == MarkShape::Square && speciesMark("Zebra").shape == MarkShape::Square);
    CHECK(speciesMark("Lion").letter == '?');                  // the lion marker was removed with the lion
    CHECK(speciesMark("Heron").shape == MarkShape::Diamond && speciesMark("Mallard").shape == MarkShape::Diamond && speciesMark("Ptarmigan").shape == MarkShape::Diamond);
    CHECK(speciesMark("Fox").shape == MarkShape::Disc && std::string(speciesMark("RedDeerCalf").group) == "Red deer");
    NEAR(contrastRatio(0xFFFFFF, 0x000000), 21.f, .01f);
    NEAR(contrastRatio(0x123456, 0x123456), 1.f, 1e-4f);
    // The nearby list: groups, nearest first, within range, with distance and direction from where the player stands and faces.
    const glm::vec2 me(0.f, 0.f);
    std::vector<AnimalPoint> an = {
        {1, "RedDeerStag", "Red deer (stag)", {0.f, -100.f}},     // 100 m north
        {2, "RedDeerHind", "Red deer (hind)", {0.f, -150.f}},
        {3, "RedDeerHind", "Red deer (hind)", {20.f, -160.f}},
        {4, "Fox", "Red fox", {60.f, 0.f}},                       // 60 m east
        {5, "Elephant", "Elephant", {-250.f, 0.f}},               // 250 m west
        {6, "Zebra", "Zebra", {0.f, 800.f}},                      // 800 m south: out of range
        {7, "Heron", "Grey heron", {0.f, 300.f}},                 // 300 m south
    };
    const auto close = nearbyGroups(an, me, 0.f, 400.f, 6);
    CHECK(close.size() == 4);   // fox, red deer, elephant, heron (the zebra is too far)
    if (close.size() == 4) {
        CHECK(close[0].group == "Fox" && close[1].group == "Red deer" && close[2].group == "Elephant" && close[3].group == "Grey heron");
        CHECK(close[1].count == 3 && close[1].nearestId == 1);
        NEAR(close[0].distanceM, 60.f, .01f); NEAR(close[0].bearingDeg, 90.f, .01f);   // east
        NEAR(close[1].bearingDeg, 0.f, .01f);                                          // north
        NEAR(close[3].bearingDeg, 180.f, .01f);                                        // south
    }
    for (size_t i = 1; i < close.size(); i++) CHECK(close[i].distanceM >= close[i - 1].distanceM);
    for (const auto& c : close) CHECK(std::abs(c.relativeDeg) <= 180.f);
    CHECK(nearbyGroups(an, me, 0.f, 400.f, 2).size() == 2);
    CHECK(nearbyGroups(an, me, 0.f, 50.f, 6).empty());
    CHECK(nearbyGroups({}, me, 0.f, 400.f, 6).empty());
    // Facing: turned to face the fox (due east) it is straight ahead; turned the other way it is behind.
    { const float yawEast = std::atan2(1.f, 0.f);   // yaw 0 faces +Z; yaw = atan2(dx, dz) faces any direction
      const auto f = nearbyGroups(an, me, yawEast, 400.f, 6); CHECK(!f.empty() && f[0].group == "Fox" && std::abs(f[0].relativeDeg) < .01f);
      const auto b = nearbyGroups(an, me, yawEast + 3.14159265f, 400.f, 6); CHECK(!b.empty() && std::abs(std::abs(b[0].relativeDeg) - 180.f) < .01f); }
    // G: one entry per species over the whole reserve, nearest first; pressing again walks to the next and wraps.
    const auto per = nearestPerSpecies(an, me, 0.f);
    CHECK(per.size() == 6 && per[0].speciesId == "Fox" && per[1].speciesId == "RedDeerStag" && per[5].speciesId == "Zebra");
    std::vector<std::string> order;
    std::string cur;
    for (int i = 0; i < 8; i++) { const NearbyEntry* e = nextAfter(per, cur); order.push_back(e->speciesId); cur = e->speciesId; }
    CHECK(order[0] == "Fox" && order[1] == "RedDeerStag" && order[5] == "Zebra" && order[6] == "Fox" && order[7] == "RedDeerStag");
    CHECK(nextAfter(per, "Nothing")->speciesId == "Fox");
    CHECK(nextAfter({}, "Fox") == nullptr);
    if (close.size() == 4) CHECK(nearbyRowText(close[1]).find("Red deer x3") != std::string::npos && nearbyRowText(close[0]).find("Fox") != std::string::npos && nearbyRowText(close[0]).find("60 m E") != std::string::npos);
}

// --- licences: every recording and every introduced model is documented ----------------------------------------------------------
static void testAssetDocumentation() {
    std::ifstream f("assets/audio/CREDITS.md");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string credits = ss.str();
    CHECK(credits.size() > 3000);
    for (const auto& c : loadClipList()) CHECK(credits.find(c.id) != std::string::npos);
    for (const char* term : {"CC0", "CC BY 4.0", "CC BY-SA 4.0", "CC BY-SA 3.0", "CC BY 2.5", "Share-alike", "synthesised", "assets_src/audio"}) CHECK(credits.find(term) != std::string::npos);
    std::ifstream s("assets_src/audio/SOURCES.json");
    CHECK(bool(s));
    std::vector<assets::ManifestEntry> m;
    std::string err;
    CHECK(assets::loadManifest("assets/manifest.csv", m, err));
    int audioRows = 0;
    for (const auto& e : m) if (e.type == "wildlife audio recording") { audioRows++; CHECK(!e.licence.empty() && !e.source.empty() && !e.creator.empty()); }
    CHECK(audioRows >= 14);
}

int main() {
    testEnvironment();
    testOptics();
    testEvaluation();
    testPerception();
    testScatter();
    testManifest();
    testReserve();
    testPathfind();
    testMapView();
    testBehaviour();
    testFlyers();
    testDetection();
    testPngMeta();
    testGaits();
    testSafariSpecies();
    testWildlifeModels();
    testAudioMath();
    testWildlifeCalls();
    testMixerAndMute();
    testControls();
    testFocus();
    testNearby();
    testAssetDocumentation();
    printf("%d checks, %d failures\n", gChecks, gFails);
    return gFails ? 1 : 0;
}
