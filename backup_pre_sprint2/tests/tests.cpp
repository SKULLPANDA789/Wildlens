// Automated tests for the pure logic. Run: build/Release/wl_tests.exe (from the repo root).
#include <cmath>
#include <cstdio>

#include "assets/manifest.hpp"
#include "photo/evaluate.hpp"
#include "photo/optics.hpp"
#include "wildlife/perception.hpp"
#include "world/rng_scatter.hpp"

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

int main() {
    testOptics();
    testEvaluation();
    testPerception();
    testScatter();
    testManifest();
    printf("%d checks, %d failures\n", gChecks, gFails);
    return gFails ? 1 : 0;
}
