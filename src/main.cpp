// WILDLENS entry point. --auto <name> runs a scripted, repeatable session that presses the same named actions a
// player would, for evidence screenshots and regression checks.
#include <GLFW/glfw3.h>
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/log.hpp"
#include "core/platform.hpp"
#include "player/movement/gaits.hpp"
#include "engine/game.hpp"
#include "player/navigation/mapview.hpp"
#include "player/navigation/pathfind.hpp"

using namespace wl;

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
// A normal launch (not --auto) is a windowed program without a console (WIN32_EXECUTABLE), so a start-up failure or a crash would
// otherwise vanish silently: tell the player in a message box. Scripted runs never show one (nothing may block a test run).
static bool gInteractive = false;
static void showError(const std::string& text) {
    if (gInteractive) MessageBoxA(nullptr, text.c_str(), "WILDLENS", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}
// Writes a symbolised stack to the log on an unhandled exception, so crashes are diagnosable in the field.
static LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
    HANDLE proc = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(proc, nullptr, TRUE);
    logError("CRASH code 0x%08lx at %p", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    CONTEXT ctx = *ep->ContextRecord;
    STACKFRAME64 f{};
    f.AddrPC.Offset = ctx.Rip; f.AddrPC.Mode = AddrModeFlat;
    f.AddrFrame.Offset = ctx.Rbp; f.AddrFrame.Mode = AddrModeFlat;
    f.AddrStack.Offset = ctx.Rsp; f.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 20 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, GetCurrentThread(), &f, &ctx, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr); i++) {
        char buf[sizeof(SYMBOL_INFO) + 256] = {};
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        DWORD ld = 0;
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof line;
        bool hasSym = SymFromAddr(proc, f.AddrPC.Offset, &disp, sym);
        bool hasLine = SymGetLineFromAddr64(proc, f.AddrPC.Offset, &ld, &line);
        logError("  #%d %s (%s:%lu)", i, hasSym ? sym->Name : "?", hasLine ? line.FileName : "?", hasLine ? line.LineNumber : 0ul);
    }
    showError("WILDLENS stopped because of an internal error.\n\nThe details are in wildlens.log, next to wildlens.exe.");
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

// A scripted step. `duration` is SIMULATION time in seconds: scripted runs advance in fixed 1/30 s frames, so a step is
// duration * 30 frames whatever the machine's frame rate. `render = false` runs the step simulation-only (no drawing).
struct Step {
    float duration;
    std::function<void(game::Game&)> onStart;
    std::function<void(game::Game&)> onEnd;
    std::vector<Action> hold;
    bool render = true;
    std::function<void(game::Game&)> onFrame;   // called before every frame of the step
    std::function<bool(game::Game&)> until;     // the step ends early as soon as this returns true (`duration` is then a time limit)
};

// Searches around a target for standing ground with a clear line of sight, so repeatable shots are never
// accidentally framed against a hillside.
static glm::vec2 findVista(game::Game& g, glm::vec2 target, float targetH, float dMin, float dMax, float hMin, float hMax) {
    glm::vec2 best = target;
    float bestScore = -1e9f;
    for (int a = 0; a < 96; a++) {
        float ang = a / 96.f * 6.2831853f;
        for (float d = dMin; d <= dMax; d += (dMax - dMin) / 10.f) {
            glm::vec2 p = target + glm::vec2(std::cos(ang), std::sin(ang)) * d;
            float h = g.world.groundHeight(p);
            if (h < hMin || h > hMax || g.world.terrain.slopeAt(p.x, p.y) > .2f || g.world.terrain.maskAt(p.x, p.y).r > .25f) continue;
            float clearance = 1e9f;
            for (int s = 1; s < 60; s++) {
                float t = s / 60.f;
                glm::vec2 q = glm::mix(p, target, t);
                float ray = glm::mix(h + 1.7f, targetH, t);
                clearance = std::min(clearance, ray - g.world.groundHeight(q));
            }
            if (clearance < .5f) continue;
            float score = std::min(clearance, 25.f) + h * .05f;
            if (score > bestScore) { bestScore = score; best = p; }
        }
    }
    return best;
}
static void shootVista(game::Game& g, float dMin, float dMax, float hMin, float hMax, float aimH) {
    glm::vec2 c = world::lochCenter();
    glm::vec2 p = findVista(g, c, aimH, dMin, dMax, hMin, hMax);
    g.setPose(glm::vec3(p.x, g.world.groundHeight(p), p.y), 0, 0);
    g.lookAtPoint(glm::vec3(c.x, aimH, c.y));
}

// Picks a viewing direction around an animal with a clear line of sight over terrain and past the woodland.
static float clearAngle(game::Game& g, wildlife::Animal& a, float dist, float eye, float preferredDeg) {
    float bestDeg = preferredDeg, bestClear = -1e9f;
    for (int k = 0; k < 24; k++) {
        float deg = preferredDeg + k * 15.f;
        float ang = a.yaw + glm::radians(deg);
        glm::vec2 p = a.pos + glm::vec2(std::sin(ang), std::cos(ang)) * dist;
        float h = g.world.groundHeight(p);
        if (h < .3f) continue;
        float clear = 1e9f;
        for (int s = 1; s < 30; s++) {
            float t = s / 30.f;
            glm::vec2 q = glm::mix(p, a.pos, t);
            float ray = glm::mix(h + eye, a.headPos.y, t);
            clear = std::min(clear, ray - g.world.groundHeight(q) - g.world.terrain.maskAt(q.x, q.y).r * 14.f);
        }
        if (clear > 1.1f) return deg;
        if (clear > bestClear) { bestClear = clear; bestDeg = deg; }
    }
    return bestDeg;
}

static wildlife::Animal* nearestStag(game::Game& g) { return g.wild.nearest(g.playerPos(), "RedDeerStag"); }

// One-shot focus for scripted runs, as a player does it: put the reticle on the animal's head, give the depth read-back a few frames to
// catch up with the view, press F once, and let the lens arrive. There is no autofocus to lean on, so every shot that must be sharp calls this.
static void focusOn(std::vector<Step>& s, std::function<wildlife::Animal*(game::Game&)> pick, std::function<void(game::Game&)> after = nullptr,
                    std::function<glm::vec3(wildlife::Animal&)> aimPoint = nullptr) {
    auto aim = [pick, aimPoint](game::Game& g) { if (wildlife::Animal* a = pick(g)) g.lookAtPoint(aimPoint ? aimPoint(*a) : a->headPos); };
    Step look;
    look.duration = .5f; look.onStart = aim; look.onFrame = aim;
    s.push_back(std::move(look));
    Step press;
    press.duration = 1.2f; press.hold = {Action::Focus}; press.onFrame = aim; press.onEnd = after;
    s.push_back(std::move(press));
}
static std::vector<Step> evidenceScript(const std::string& outDir, int presetArg) {
    std::vector<Step> s;
    auto shot = [outDir](const char* name) { return [outDir, name](game::Game& g) { g.screenshot(outDir + "/" + name + ".png"); logInfo("shot %s", name); }; };
    auto stag = [](game::Game& g) { return g.wild.nearest(g.playerPos(), "RedDeerStag"); };

    s.push_back({.5f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; }, nullptr, {}});
    // Wide establishing view, from the hillside above the loch.
    s.push_back({3.0f, [](game::Game& g) { shootVista(g, 420.f, 900.f, 18.f, 110.f, 3.f); g.hideHud = true; }, shot("01_establishing"), {}});
    // From the meadow, towards the herd.
    s.push_back({2.5f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 42.f, clearAngle(g, *a, 42.f, 1.68f, 62.f), 1.68f); }, shot("02_animal_midrange"), {}});
    s.push_back({2.5f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 5.5f, clearAngle(g, *a, 5.5f, 1.2f, 78.f), 1.2f); }, shot("03_animal_closeup"), {}});
    s.push_back({2.5f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); g.teleportNear(*a, 22.f, clearAngle(g, *a, 22.f, 1.4f, 40.f), 1.4f); }, shot("04_hind_and_herd"), {}});
    // Viewfinder through the telephoto: raise, aim the reticle at the stag, press F once to focus, full-press to shoot.
    s.push_back({.2f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 60.f, clearAngle(g, *a, 60.f, 1.68f, 70.f), 1.68f); g.hideHud = false; }, nullptr, {Action::RaiseCamera}});
    s.push_back({.6f, [](game::Game& g) { g.rig.s.focal = 400.f; }, nullptr, {}});
    focusOn(s, stag, shot("05_viewfinder"));
    s.push_back({.25f, nullptr, nullptr, {Action::ShutterFull}});
    s.push_back({.8f, nullptr, nullptr, {}});
    s.push_back({.2f, nullptr, nullptr, {Action::OpenReview}});
    s.push_back({.8f, nullptr, shot("06_photo_review"), {}});
    s.push_back({.2f, nullptr, nullptr, {Action::OpenReview}});
    s.push_back({.2f, nullptr, nullptr, {Action::RaiseCamera}});
    // Head portrait through the long prime, to show fur, eye and shallow depth of field.
    s.push_back({.25f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 40.f, clearAngle(g, *a, 40.f, 1.68f, 55.f), 1.68f); g.rig.raised = true; g.rig.setLens(2); g.rig.s.focal = 600.f; g.hideHud = false; }, nullptr, {}});
    focusOn(s, stag, shot("05b_viewfinder_600mm"));
    s.push_back({.3f, nullptr, nullptr, {Action::ShutterFull}});
    s.push_back({.6f, [](game::Game& g) { g.rig.raised = false; }, nullptr, {}});
    // Heron in the shallows with the mid zoom.
    s.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "Heron"); g.hideHud = true; g.teleportNear(*a, 22.f, clearAngle(g, *a, 22.f, 1.4f, 80.f), 1.4f); }, shot("07_heron_shallows"), {}});
    // Loch view with reflection.
    s.push_back({2.f, [](game::Game& g) { shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("08_loch_reflection"), {}});
    // The other weather states, same viewpoint, same fixed daylight.
    s.push_back({3.f, [](game::Game& g) { g.startExpedition(1); g.hideHud = true; g.freezeWildlifePerception = true; shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("09_misty"), {}});
    s.push_back({3.f, [](game::Game& g) { g.startExpedition(2); g.hideHud = true; g.freezeWildlifePerception = true; shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("10_overcast_rain"), {}});
    (void)presetArg;
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
    return s;
}

// Fixed-daylight verification. The game has no time of day: the sun must stand at the same place at the start of every
// expedition, for every weather preset, and after hours of simulated play, while the weather itself still differs between presets.
// Also takes the same two views (the glen from a vista, and a stag from 42 m) in each weather, for the before/after pictures.
struct DaylightState {
    glm::vec3 dir{0}, lux{0};
    bool have = false;
    float maxDirDelta = 0, maxLuxDeltaRel = 0, minElev = 1e9f, maxElev = -1e9f;
    int checks = 0;
    float cloud[3]{}, fog[3]{}, rain[3]{};
};
static std::vector<Step> daylightScript(const std::string& outDir) {
    auto D = std::make_shared<DaylightState>();
    auto check = [D](game::Game& g, const char* what, int preset) {
        const auto& e = g.world.env;
        if (!D->have) { D->dir = e.sunDir; D->lux = e.sunLux; D->have = true; }
        float dd = glm::length(e.sunDir - D->dir), dl = glm::length(e.sunLux - D->lux) / std::max(1.f, glm::length(D->lux));
        D->maxDirDelta = std::max(D->maxDirDelta, dd);
        D->maxLuxDeltaRel = std::max(D->maxLuxDeltaRel, dl);
        D->minElev = std::min(D->minElev, e.sunElevationDeg());
        D->maxElev = std::max(D->maxElev, e.sunElevationDeg());
        D->checks++;
        logInfo("DAYLIGHT %-18s weather=%-16s sunElevation=%.2f azimuth=%.2f lux=(%.0f %.0f %.0f) dirDelta=%.2e luxDeltaRel=%.2e cloud=%.2f fog=%.5f rain=%.2f wind=%.2f wetness=%.2f",
                what, world::Environment::weatherName(preset), e.sunElevationDeg(), e.sunAzimuthDeg(), e.sunLux.x, e.sunLux.y, e.sunLux.z, dd, dl, e.cloudCover, e.fogDensity, e.rain, e.windStrength, e.wetness);
    };
    std::vector<Step> s;
    for (int p = 0; p < 3; p++) {
        std::string tag = std::string("d") + std::to_string(p) + "_" + (p == 0 ? "clear" : p == 1 ? "misty" : "overcast_showers");
        Step a;
        a.duration = 3.f;
        a.onStart = [p, D, check](game::Game& g) {
            g.startExpedition(p);
            g.hideHud = true; g.freezeWildlifePerception = true;
            shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f);
            check(g, "expedition start", p);
            D->cloud[p] = g.world.env.cloudCover; D->fog[p] = g.world.env.fogDensity; D->rain[p] = g.world.env.rain;
        };
        a.onEnd = [outDir, tag](game::Game& g) { g.screenshot(outDir + "/" + tag + "_vista.png"); };
        s.push_back(std::move(a));
        Step b;
        b.duration = 2.5f;
        b.onStart = [](game::Game& g) { auto* st = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*st, 42.f, clearAngle(g, *st, 42.f, 1.68f, 62.f), 1.68f); };
        b.onEnd = [outDir, tag, p, check](game::Game& g) { g.screenshot(outDir + "/" + tag + "_stag.png"); check(g, "after 5.5 s", p); };
        s.push_back(std::move(b));
    }
    // Hours of play: the old clock would have run from late afternoon into night within this time.
    Step longRun;
    longRun.duration = 10800.f;   // 3 simulated hours (9 hours of the old in-game clock)
    longRun.render = false;
    longRun.onStart = [check](game::Game& g) { g.startExpedition(0); g.hideHud = true; g.freezeWildlifePerception = true; check(g, "long run begins", 0); };
    longRun.onEnd = [check](game::Game& g) { check(g, "long run ends (3 h)", 0); };
    s.push_back(std::move(longRun));
    Step done;
    done.duration = .1f;
    done.onEnd = [D](game::Game& g) {
        bool sunFixed = D->maxDirDelta < 1e-6f && D->maxLuxDeltaRel < 1e-6f;
        bool daylight = D->minElev > 20.f && D->maxElev < 60.f && D->lux.y > 20000.f;
        bool weatherVaries = D->cloud[0] != D->cloud[1] && D->cloud[1] != D->cloud[2] && D->rain[2] > .05f && D->rain[0] == 0.f && D->fog[1] > D->fog[0] * 10.f;
        logInfo("DAYLIGHT VERDICT %s: sunFixed=%d (max direction change %.1e, max lux change %.1e over %d checks), daylight=%d (elevation %.2f..%.2f deg), weatherStillVaries=%d",
                (sunFixed && daylight && weatherVaries) ? "PASS" : "FAIL", int(sunFixed), D->maxDirDelta, D->maxLuxDeltaRel, D->checks, int(daylight), D->minElev, D->maxElev, int(weatherVaries));
        g.wantExit = true;
    };
    s.push_back(std::move(done));
    return s;
}

// Timed traversal test (Sprint 2, S2-03). With the animals' perception switched off, the player walks to the nearest animal of
// each objective species along an A* route, using the real controls (walk speed, collision, slope and water rules), and then
// sprints into each edge of the reserve. Every leg logs its simulated time and distance; the run proves the objectives are
// reachable and that the reserve cannot be left.
static std::vector<Step> routeScript(const std::vector<const char*>& speciesList = {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Heron", "Fox", "MountainHare"}, bool sprint = false, bool boundary = true) {
    struct Leg { std::string species; int id = 0; std::vector<glm::vec2> path; size_t idx = 1; double t0 = 0, lastPlan = 0; float walked = 0, plannedM = 0, straightM = 0; glm::vec3 last{0}; bool ok = false; };
    auto walkable = [](game::Game& g) {
        return [&g](glm::vec2 p) { return world::Reserve::contains(p) && g.world.groundHeight(p) > -.5f && g.world.terrain.slopeAt(p.x, p.y) < .45f && !g.world.blocked(p, 1.f); };
    };
    auto plan = [walkable](game::Game& g, glm::vec2 goal) {
        return world::findPath({g.playerPos().x, g.playerPos().z}, goal, world::Reserve::min(), world::Reserve::max(), 3.f, walkable(g));
    };
    std::vector<Step> s;
    s.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}, false});
    int legNo = 0;
    for (const char* sp : speciesList) {
        auto L = std::make_shared<Leg>();
        L->species = sp;
        int no = ++legNo;
        Step st;
        st.duration = 1800.f;   // time limit: 30 simulated minutes
        st.render = false;
        st.hold = sprint ? std::vector<Action>{Action::MoveForward, Action::Sprint} : std::vector<Action>{Action::MoveForward};   // normal walking pace, or Shift + W
        st.onStart = [L, plan](game::Game& g) {
            auto* a = g.wild.nearest(g.playerPos(), L->species);
            L->id = a->id;
            L->path = plan(g, a->pos);
            L->idx = 1;
            L->t0 = L->lastPlan = g.simSeconds();
            L->last = g.playerPos();
            L->walked = 0;
            L->plannedM = world::pathLength(L->path);
            L->straightM = glm::distance(glm::vec2(g.playerPos().x, g.playerPos().z), a->pos);
            if (L->path.empty()) logError("ROUTE %s: no walkable path from (%.0f,%.0f) to (%.0f,%.0f)", L->species.c_str(), g.playerPos().x, g.playerPos().z, a->pos.x, a->pos.y);
        };
        st.onFrame = [L, plan](game::Game& g) {
            auto* a = g.wild.byId(L->id);
            glm::vec3 p = g.playerPos();
            L->walked += glm::distance(glm::vec2(p.x, p.z), glm::vec2(L->last.x, L->last.z));
            L->last = p;
            if (g.simSeconds() - L->lastPlan > 12.0) { L->path = plan(g, a->pos); L->idx = 1; L->lastPlan = g.simSeconds(); }   // the animal wanders: re-plan
            glm::vec2 here(p.x, p.z);
            while (L->idx < L->path.size() && glm::distance(here, L->path[L->idx]) < 2.5f) L->idx++;
            glm::vec2 wp = L->idx < L->path.size() ? L->path[L->idx] : a->pos;
            g.lookAtPoint(glm::vec3(wp.x, g.world.groundHeight(wp) + 1.68f, wp.y));
        };
        st.until = [L](game::Game& g) {
            auto* a = g.wild.byId(L->id);
            L->ok = glm::distance(glm::vec2(g.playerPos().x, g.playerPos().z), a->pos) < 25.f;
            return L->ok;
        };
        st.onEnd = [L, no](game::Game& g) {
            logInfo("ROUTE leg %d %-13s reached=%d simTime=%6.1fs (%.1f min) walked=%5.0fm plannedPath=%5.0fm straightLine=%5.0fm", no, L->species.c_str(), int(L->ok), g.simSeconds() - L->t0, (g.simSeconds() - L->t0) / 60.0,
                    L->walked, L->plannedM, L->straightM);
        };
        s.push_back(std::move(st));
    }
    // Walk into each edge of the reserve at sprint speed from open ground nearby; the player must stop on the line.
    struct Edge { const char* name; float x, z, yaw; };
    if (boundary) for (Edge e : {Edge{"north", -1200.f, -800.f, glm::pi<float>()}, Edge{"west", -1800.f, 300.f, -glm::half_pi<float>()}, Edge{"south", -1700.f, 1000.f, 0.f}, Edge{"east", -60.f, -800.f, glm::half_pi<float>()}}) {
        Step st;
        st.duration = 60.f;
        st.render = false;
        st.hold = {Action::MoveForward, Action::Sprint};
        st.onStart = [e](game::Game& g) { g.setPose(glm::vec3(e.x, g.world.groundHeight({e.x, e.z}), e.z), e.yaw, 0.f); };
        st.onEnd = [e](game::Game& g) {
            glm::vec2 p(g.playerPos().x, g.playerPos().z);
            logInfo("BOUNDARY edge=%-5s start=(%.0f,%.0f) end=(%.1f,%.1f) distanceToEdge=%.2fm insideReserve=%d", e.name, e.x, e.z, p.x, p.y, world::Reserve::edgeDistance(p), int(world::Reserve::contains(p)));
        };
        s.push_back(std::move(st));
    }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// Screenshots of the reserve: the start view, each edge looking outward, and an overview from the high ridge (Sprint 2, S2-03).
static std::vector<Step> reserveTourScript(const std::string& outDir) {
    std::vector<Step> s;
    auto at = [](float x, float z, float yawDeg, float pitchDeg, const char* file, const std::string& dir) {
        Step st;
        st.duration = 1.5f;
        st.onStart = [x, z, yawDeg, pitchDeg](game::Game& g) { g.hideHud = true; g.setPose(glm::vec3(x, g.world.groundHeight({x, z}), z), glm::radians(yawDeg), glm::radians(pitchDeg)); };
        st.onEnd = [file, dir](game::Game& g) { g.screenshot(dir + "/" + file + ".png"); logInfo("shot %s", file); };
        return st;
    };
    s.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}});
    s.push_back(at(-1152.f, 768.f, 70.f, 2.f, "r01_start_looking_at_loch", outDir));     // yaw: 0 = south (+Z), 90 = east (+X)
    s.push_back(at(-1200.f, -890.f, 180.f, 2.f, "r02_north_edge_looking_out", outDir));
    s.push_back(at(-1890.f, 300.f, -90.f, 2.f, "r03_west_edge_looking_out", outDir));
    s.push_back(at(-1700.f, 1090.f, 0.f, 2.f, "r04_south_edge_looking_out", outDir));
    s.push_back(at(-1650.f, -550.f, 130.f, -9.f, "r05_ridge_overview_to_loch", outDir));
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
    return s;
}

// Marker-follow test (Sprint 2, S2-04). The player chases the tracked stag at sprint speed so the herd flees; on every frame the
// navigation marker, distance and bearing are compared with the animal's own state, computed independently. Also exercises the
// target-cycling keys and the "animal not available" paths. Logs a PASS/FAIL verdict.
static std::vector<Step> trackingScript() {
    struct Result { long frames = 0, markerErrors = 0, distErrors = 0, bearingErrors = 0, invalid = 0; double maxMarker = 0, maxDist = 0, maxBearing = 0, animalPath = 0; glm::vec2 last{0}; bool haveLast = false; int id = 0; };
    auto R = std::make_shared<Result>();
    std::vector<Step> s;
    s.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; }, nullptr, {}, false});
    Step chase;
    chase.duration = 120.f;
    chase.render = false;
    chase.hold = {Action::MoveForward, Action::Sprint};
    chase.onStart = [R](game::Game& g) {
        R->id = g.nav.animalId;
        g.teleportNear(*g.wild.byId(R->id), 110.f, 90.f, 1.68f);   // start close enough that the sprint disturbs the herd within seconds
        g.updateTracking();
        logInfo("TRACKING start: tracking %s (id %d) at distance %.0f m", g.nav.speciesName.c_str(), g.nav.animalId, g.nav.distanceM);
    };
    chase.onFrame = [R](game::Game& g) {
        auto* a = g.wild.byId(R->id);
        R->frames++;
        if (!g.nav.valid || !a) { R->invalid++; return; }
        // The marker must be the animal's position right now.
        double me = glm::distance(g.nav.world, a->pos);
        R->maxMarker = std::max(R->maxMarker, me);
        if (me > 1e-4) R->markerErrors++;
        // And the map must put it where the maths says: world -> screen -> world loses nothing.
        world::MapView mv;
        mv.centreWorld = g.playerXZ(); mv.centreScreen = {960.f, 540.f}; mv.metresPerPixel = 2.f; mv.rotation = world::headingRotation(g.yaw);
        double me2 = glm::distance(mv.toWorld(mv.toScreen(g.nav.world)), a->pos);
        R->maxMarker = std::max(R->maxMarker, me2);
        if (me2 > .01) R->markerErrors++;
        // Distance: independent formula from the two positions.
        double dx = double(a->pos.x) - g.playerPos().x, dz = double(a->pos.y) - g.playerPos().z, dist = std::sqrt(dx * dx + dz * dz);
        double de = std::abs(dist - g.nav.distanceM);
        R->maxDist = std::max(R->maxDist, de);
        if (de > .5) R->distErrors++;
        // Bearing relative to the facing direction, from the forward and right vectors rather than from the compass maths.
        double fx = std::sin(g.yaw), fz = std::cos(g.yaw), rx = -fz, rz = fx;
        double rel = glm::degrees(std::atan2(dx * rx + dz * rz, dx * fx + dz * fz));
        double be = std::abs(std::remainder(rel - g.nav.relativeDeg, 360.0));
        R->maxBearing = std::max(R->maxBearing, be);
        if (be > .05) R->bearingErrors++;
        if (R->haveLast) R->animalPath += glm::distance(R->last, a->pos);
        R->last = a->pos; R->haveLast = true;
        g.lookAtPoint(glm::vec3(a->pos.x, a->y + 1.2f, a->pos.y));   // keep chasing it
    };
    chase.onEnd = [R](game::Game& g) {
        int failed = 0;
        // Cycling: T walks through the unfinished objectives and then switches tracking off.
        g.clearTracking();
        std::string order;
        for (int i = 0; i < 8; i++) { g.cycleTracking(); order += (g.nav.valid ? g.nav.speciesId : std::string("off")) + (i < 7 ? ", " : ""); }
        logInfo("TRACKING T cycle: %s", order.c_str());
        // Unavailable animals: an invalid id is refused without changing the target; a vanished target falls back to its species.
        g.trackObjective(1);
        int before = g.nav.animalId;
        bool refused = !g.trackAnimal(99999);
        bool unchanged = g.nav.animalId == before && g.nav.valid;
        g.trackedId = 99999;   // as if the animal had left the world
        g.updateTracking();
        bool fellBack = g.nav.valid && g.nav.speciesId == "RedDeerHind" && g.nav.animalId != 99999;
        g.clearTracking();
        bool cleared = !g.nav.valid && g.trackedId == 0;
        logInfo("TRACKING unavailable-animal handling: invalid id refused=%d target unchanged=%d vanished target falls back to species=%d tracking clears cleanly=%d", int(refused), int(unchanged), int(fellBack), int(cleared));
        if (!(refused && unchanged && fellBack && cleared)) failed++;
        if (R->markerErrors || R->distErrors || R->bearingErrors || R->invalid || R->animalPath < 100.0) failed++;
        logInfo("TRACKING frames=%ld invalid=%ld markerErrors=%ld (max %.6f m) distanceErrors=%ld (max %.4f m) bearingErrors=%ld (max %.5f deg) animalMovedTotal=%.0f m", R->frames, R->invalid, R->markerErrors, R->maxMarker, R->distErrors, R->maxDist, R->bearingErrors, R->maxBearing, R->animalPath);
        logInfo("TRACKING VERDICT: %s", failed ? "FAIL" : "PASS");
        g.wantExit = true;
    };
    s.push_back(std::move(chase));
    return s;
}

// Per-species reaction test (Sprint 2, S2-05). For the red deer hind, the mountain hare and the fox, and for three ways of
// approaching (walking, crouching, sprinting): the world is reset to its seeded state, the player approaches from about 150 m,
// stands still for 3 s once the animal runs (or on contact), then walks away until the animal is calm again. Logs where each
// reaction began, the flight length and speed, the recovery time, and how closely the animation's foot speed matched the
// animal's real speed while it moved (a large mismatch would look like sliding).
static std::vector<Step> speciesScript(const std::vector<std::string>& speciesList = {"RedDeerHind", "MountainHare", "Fox"}, bool landApproach = false) {
    struct Run {
        std::string species, gait;
        int id = 0;
        double t0 = 0, retreatT0 = 0;
        wildlife::BrainMode last = wildlife::BrainMode::Calm;
        float alertAt = -1, withdrawAt = -1, fleeAt = -1, flightM = 0, peak = 0, ratioMin = 1e9f, ratioMax = 0;
        std::string modes;
        bool retreating = false;
        double recovered = -1;
    };
    struct Gait { const char* name; std::vector<Action> hold; };
    const Gait gaits[] = {{"walk", {Action::MoveForward}}, {"crouch", {Action::MoveForward, Action::Crouch}}, {"sprint", {Action::MoveForward, Action::Sprint}}};
    std::vector<Step> s;
    s.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; }, nullptr, {}, false});
    for (const std::string& species : speciesList)
        for (const Gait& gt : gaits) {
            auto R = std::make_shared<Run>();
            R->species = species;
            R->gait = gt.name;
            auto animal = [R](game::Game& g) { return g.wild.byId(R->id); };
            auto observe = [R, animal](game::Game& g) {
                wildlife::Animal* a = animal(g);
                if (!a) return;
                float d = glm::distance(g.playerXZ(), a->pos);
                if (a->brain.mode != R->last) {
                    using M = wildlife::BrainMode;
                    R->modes += a->brain.mode == M::Watching ? 'W' : a->brain.mode == M::Withdrawing ? 'D' : a->brain.mode == M::Fleeing ? 'F' : a->brain.mode == M::Recovering ? 'R' : 'C';
                    if (!R->retreating) {
                        if (a->brain.mode == M::Watching && R->alertAt < 0) R->alertAt = d;
                        if (a->brain.mode == M::Withdrawing && R->withdrawAt < 0) R->withdrawAt = d;
                        if (a->brain.mode == M::Fleeing && R->fleeAt < 0) R->fleeAt = d;
                    }
                    R->last = a->brain.mode;
                }
                if (a->brain.mode == wildlife::BrainMode::Fleeing) { R->flightM = glm::distance(a->pos, a->fleeOrigin); R->peak = std::max(R->peak, a->speed); }
                // Animation foot speed (clip stance speed x playback rate) against the real speed, while it moves at pace.
                const auto& rig = a->sp->rig;
                const float topSpeed = a->brain.mode == wildlife::BrainMode::Fleeing ? (a->sp->profile->fleeSpeed > 0.f ? a->sp->profile->fleeSpeed : a->sp->runSpeed) : a->sp->profile->withdrawSpeed;
                if (a->speed > .9f * topSpeed && a->anim.clipA >= 0 && (a->brain.mode == wildlife::BrainMode::Fleeing || a->brain.mode == wildlife::BrainMode::Withdrawing)) {   // steady pace only
                    float natural = rig.clipGroundSpeed[size_t(a->anim.clipA)] * a->scale;
                    if (a->anim.clipA == a->sp->cRun && a->sp->profile->runClipSpeed > 0.f) natural = a->sp->profile->runClipSpeed * a->scale;
                    if (natural > .05f && std::abs(a->speed - a->anim.rateA * natural) < 99.f) {
                        float ratio = a->anim.rateA * natural / a->speed;   // 1 = feet exactly keep pace with the body
                        R->ratioMin = std::min(R->ratioMin, ratio);
                        R->ratioMax = std::max(R->ratioMax, ratio);
                    }
                }
            };
            Step setup;
            setup.duration = .1f;
            setup.render = false;
            setup.onStart = [R, species, landApproach](game::Game& g) {
                g.wild.reset();
                for (auto& a : g.wild.animals()) if (a.sp->id == species) { R->id = a.id; break; }
                wildlife::Animal* a = g.wild.byId(R->id);
                if (!landApproach) {
                    g.teleportNear(*a, 150.f, clearAngle(g, *a, 150.f, 1.68f, 90.f), 1.68f);
                } else {
                    // The safari animals stand on shore clearings and open heath: start as far out as a straight, dry, obstacle-free walk allows
                    // (150 m where there is one; an elephant by the loch has woods on one side and water on the other).
                    float bestD = 150.f, bestDeg = clearAngle(g, *a, 150.f, 1.68f, 90.f);
                    bool found = false;
                    for (float d : {150.f, 110.f, 80.f, 60.f}) {
                        for (int k = 0; k < 24 && !found; k++) {
                            const float deg = 90.f + float(k) * 15.f, ang = a->yaw + glm::radians(deg);
                            const glm::vec2 dir(std::sin(ang), std::cos(ang)), p = a->pos + dir * d;
                            bool ok = world::Reserve::contains(p, 4.f) && g.world.groundHeight(p) > .3f;
                            for (float r = 3.f; r < d && ok; r += 1.f) { const glm::vec2 q = a->pos + dir * r; ok = g.world.groundHeight(q) > -.3f && !g.world.blocked(q, .8f); }
                            if (ok) { found = true; bestD = d; bestDeg = deg; }
                        }
                        if (found) break;
                    }
                    g.teleportNear(*a, bestD, bestDeg, 1.68f);
                    logInfo("SPECIES %s starts %.0f m away over %s ground", R->species.c_str(), bestD, found ? "walkable" : "UNVERIFIED");
                }
                R->t0 = g.simSeconds();
            };
            s.push_back(std::move(setup));
            Step approach;
            approach.duration = 400.f;
            approach.render = false;
            approach.hold = gt.hold;
            approach.onFrame = [R, animal, observe](game::Game& g) {
                observe(g);
                wildlife::Animal* a = animal(g);
                g.lookAtPoint(glm::vec3(a->pos.x, a->y + .6f, a->pos.y));
            };
            approach.until = [R, animal](game::Game& g) {
                wildlife::Animal* a = animal(g);
                return glm::distance(g.playerXZ(), a->pos) < 3.f || (a->brain.mode == wildlife::BrainMode::Fleeing && a->fleeT > 1.5f);
            };
            s.push_back(std::move(approach));
            Step stand;
            stand.duration = 3.f;
            stand.render = false;
            stand.onFrame = [observe](game::Game& g) { observe(g); };
            s.push_back(std::move(stand));
            Step retreat;
            retreat.duration = 400.f;
            retreat.render = false;
            retreat.hold = {Action::MoveForward};
            retreat.onStart = [R](game::Game& g) { R->retreating = true; R->retreatT0 = g.simSeconds(); };
            retreat.onFrame = [R, animal, observe](game::Game& g) {
                observe(g);
                wildlife::Animal* a = animal(g);
                glm::vec2 away = g.playerXZ() + (g.playerXZ() - a->pos);
                g.lookAtPoint(glm::vec3(away.x, g.playerPos().y + 1.68f, away.y));
            };
            retreat.until = [R, animal](game::Game& g) {
                wildlife::Animal* a = animal(g);
                bool calm = a->brain.mode == wildlife::BrainMode::Calm && a->dist.awareness == wildlife::Awareness::Calm;
                if (calm && R->recovered < 0) R->recovered = g.simSeconds() - R->retreatT0;
                return calm;
            };
            retreat.onEnd = [R](game::Game&) {
                logInfo("SPECIES %-12s %-6s alert@%6.1fm withdraw@%6.1fm flee@%6.1fm flight=%5.1fm peakSpeed=%4.1f m/s recovered=%6.1fs animationFootSpeedRatio=[%.2f..%.2f] modes=%s", R->species.c_str(), R->gait.c_str(), R->alertAt,
                        R->withdrawAt, R->fleeAt, R->flightM, R->peak, R->recovered, R->ratioMin > 1e8f ? 0.f : R->ratioMin, R->ratioMax, R->modes.c_str());
            };
            s.push_back(std::move(retreat));
        }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// Sprint 3 (P4): the same approach protocol as `species`, for the grey heron, the mallard flock and the ptarmigan. Besides the reaction
// distances it checks, for every animal of the species on every frame, that none floats above or sinks into the ground, leaves the
// reserve, wades too deep (heron), sits on land (duck) or stands inside an obstacle; and for the flock it logs how closely the
// members take off, land and re-gather. A rendered walking pass per species saves screenshots of each stage.
static std::vector<Step> birdsScript(const std::string& outDir, const std::vector<std::string>& speciesList = {"Heron", "Mallard", "Ptarmigan"}, bool showPasses = true) {
    using wildlife::Behaviour;
    using wildlife::BrainMode;
    struct Run {
        std::string species, gait;
        int id = 0;
        double retreatT0 = 0, recovered = -1;
        BrainMode last = BrainMode::Calm;
        float alertAt = -1, withdrawAt = -1, fleeAt = -1, flightM = 0, peak = 0, startDist = 0;
        std::string modes, phases;
        bool retreating = false;
        std::map<int, double> lastAir, takeoffT, landT;
        int floating = 0, buried = 0, outside = 0, deep = 0, onLand = 0, inObstacle = 0, animalFrames = 0;
        float maxFloat = 0, maxBuried = 0, spreadStart = -1, spreadMax = 0, spreadNow = 0;
        std::set<std::string> shots, violKinds;
        std::string viol;   // where and when each kind of violation first happened
        double flightT0 = -1, landedT = -1;
    };
    struct Gait { const char* name; std::vector<Action> hold; };
    const Gait gaits[] = {{"walk", {Action::MoveForward}}, {"crouch", {Action::MoveForward, Action::Crouch}}, {"sprint", {Action::MoveForward, Action::Sprint}}};
    auto observe = [](game::Game& g, Run& R) {
        wildlife::Animal* a = g.wild.byId(R.id);
        if (!a) return;
        const double now = g.simSeconds();
        const float d = glm::distance(g.playerXZ(), a->pos);
        if (a->brain.mode != R.last) {
            R.modes += a->brain.mode == BrainMode::Watching ? 'W' : a->brain.mode == BrainMode::Withdrawing ? 'D' : a->brain.mode == BrainMode::Fleeing ? 'F' : a->brain.mode == BrainMode::Recovering ? 'R' : 'C';
            if (!R.retreating) {
                if (a->brain.mode == BrainMode::Watching && R.alertAt < 0) R.alertAt = d;
                if (a->brain.mode == BrainMode::Withdrawing && R.withdrawAt < 0) R.withdrawAt = d;
                if (a->brain.mode == BrainMode::Fleeing && R.fleeAt < 0) R.fleeAt = d;
            }
            R.last = a->brain.mode;
        }
        char ph = a->behaviour == Behaviour::TakeOff ? 'T' : a->behaviour == Behaviour::Fly ? 'F' : a->behaviour == Behaviour::Land ? 'L' : a->behaviour == Behaviour::Swim ? 'S' : a->behaviour == Behaviour::Walk ? 'w' : 0;
        if (ph && (R.phases.empty() || R.phases.back() != ph)) R.phases += ph;
        if (a->brain.mode == BrainMode::Fleeing) { R.flightM = glm::distance(a->pos, a->fleeOrigin); R.peak = std::max(R.peak, a->speed); }
        std::vector<glm::vec2> pts;
        for (auto& an : g.wild.animals()) {
            if (an.sp->id != R.species) continue;
            const bool air = an.behaviour == Behaviour::TakeOff || an.behaviour == Behaviour::Fly || an.behaviour == Behaviour::Land;
            if (air) R.lastAir[an.id] = now;
            if (an.behaviour == Behaviour::TakeOff && !R.takeoffT.count(an.id)) R.takeoffT[an.id] = now;
            if (!air && R.takeoffT.count(an.id) && !R.landT.count(an.id)) R.landT[an.id] = now;
            pts.push_back(an.pos);
            const float gh = g.world.groundHeight(an.pos);
            const bool duck = an.sp->family == wildlife::Family::Duck;
            auto it = R.lastAir.find(an.id);
            const bool settled = !air && an.flightH <= .01f && (it == R.lastAir.end() || now - it->second > 1.5);
            const float rel = an.y - (duck ? std::max(gh, world::kWaterLevel) : gh);
            R.animalFrames++;
            auto note = [&](const char* kind) {
                if (!R.violKinds.insert(kind).second) return;
                char b[260];
                std::snprintf(b, sizeof b, " [%s: animal %d %s/%s ground=%.2f y=%.2f at (%.0f,%.0f) t=%.1fs]", kind, an.id, wildlife::behaviourLabel(an.behaviour), wildlife::brainModeLabel(an.brain.mode), gh, an.y, an.pos.x, an.pos.y, now);
                R.viol += b;
            };
            if (settled && rel > .35f) { R.floating++; R.maxFloat = std::max(R.maxFloat, rel); note("floating"); }
            if (settled && rel < -.35f) { R.buried++; R.maxBuried = std::max(R.maxBuried, -rel); note("buried"); }
            if (!world::Reserve::contains(an.pos, 0.f)) { R.outside++; note("outside"); }
            if (settled && an.sp->family == wildlife::Family::Wader && gh < -.6f) { R.deep++; note("wadingTooDeep"); }
            if (settled && duck && gh > -.1f) { R.onLand++; note("duckOnLand"); }
            if (settled && !duck && g.world.blocked(an.pos, an.sp->bodyRadius * .5f)) { R.inObstacle++; note("insideObstacle"); }
        }
        float sp = 0.f;
        for (size_t i = 0; i < pts.size(); i++) for (size_t j = i + 1; j < pts.size(); j++) sp = std::max(sp, glm::distance(pts[i], pts[j]));
        R.spreadNow = sp;
        if (R.spreadStart < 0.f) R.spreadStart = sp;
        R.spreadMax = std::max(R.spreadMax, sp);
    };
    auto place = [](game::Game& g, Run& R, const std::string& species) {
        g.wild.reset();
        for (auto& a : g.wild.animals()) if (a.sp->id == species) { R.id = a.id; break; }
        wildlife::Animal* a = g.wild.byId(R.id);
        const bool hill = species == "Ptarmigan";
        const bool afloat = species == "Mallard";   // a flock on open water is reached by wading in (the player may stand in water to 0.7 m)
        glm::vec2 p = afloat ? findVista(g, a->pos, a->y + .5f, 22.f, 55.f, -.55f, 300.f) : findVista(g, a->pos, a->y + .5f, 45.f, 75.f, hill ? 100.f : .4f, hill ? 600.f : 300.f);
        if (glm::distance(p, a->pos) < 15.f) g.teleportNear(*a, 60.f, clearAngle(g, *a, 60.f, 1.68f, 90.f), 1.68f);
        else g.setPose(glm::vec3(p.x, g.world.groundHeight(p), p.y), 0, 0);
        g.lookAtPoint(glm::vec3(a->pos.x, a->y + .6f, a->pos.y));
        R.startDist = glm::distance(g.playerXZ(), a->pos);
    };
    auto report = [](Run& R) {
        std::vector<double> to, ld;
        for (auto& kv : R.takeoffT) to.push_back(kv.second);
        for (auto& kv : R.landT) ld.push_back(kv.second);
        auto span = [](const std::vector<double>& v) { return v.size() < 2 ? 0.0 : *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end()); };
        logInfo("BIRDS %-9s %-6s start=%4.0fm alert@%5.1fm withdraw@%5.1fm flee@%5.1fm flight=%5.1fm peak=%3.1f m/s recovered=%5.1fs phases=%s modes=%s | flock: tookOff=%zu landed=%zu takeoffSpread=%.2fs landSpread=%.2fs spacing start/max/end=%.1f/%.1f/%.1fm | checks over %d animal-frames: floating=%d(max %.2fm) buried=%d(max %.2fm) outsideReserve=%d wadingTooDeep=%d duckOnLand=%d insideObstacle=%d%s",
                R.species.c_str(), R.gait.c_str(), R.startDist, R.alertAt, R.withdrawAt, R.fleeAt, R.flightM, R.peak, R.recovered, R.phases.c_str(), R.modes.c_str(), to.size(), ld.size(), span(to), span(ld), R.spreadStart, R.spreadMax, R.spreadNow,
                R.animalFrames, R.floating, R.maxFloat, R.buried, R.maxBuried, R.outside, R.deep, R.onLand, R.inObstacle, R.viol.c_str());
    };
    std::vector<Step> s;
    s.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; g.quality = 0; }, nullptr, {}, false});
    for (const std::string& species : speciesList)
        for (const Gait& gt : gaits) {
            auto R = std::make_shared<Run>();
            R->species = species;
            R->gait = gt.name;
            Step setup;
            setup.duration = .1f;
            setup.render = false;
            setup.onStart = [R, species, place](game::Game& g) { g.rig.raised = false; place(g, *R, species); };
            s.push_back(std::move(setup));
            Step approach;
            approach.duration = 300.f;
            approach.render = false;
            approach.hold = gt.hold;
            approach.onFrame = [R, observe](game::Game& g) {
                observe(g, *R);
                wildlife::Animal* a = g.wild.byId(R->id);
                g.lookAtPoint(glm::vec3(a->pos.x, a->y + .6f, a->pos.y));
            };
            approach.until = [R](game::Game& g) {
                wildlife::Animal* a = g.wild.byId(R->id);
                return glm::distance(g.playerXZ(), a->pos) < 3.f || (a->brain.mode == BrainMode::Fleeing && a->brain.timer > 1.5f);
            };
            s.push_back(std::move(approach));
            Step stand;
            stand.duration = 3.f;
            stand.render = false;
            stand.onFrame = [R, observe](game::Game& g) { observe(g, *R); };
            s.push_back(std::move(stand));
            Step retreat;
            retreat.duration = 300.f;
            retreat.render = false;
            retreat.hold = {Action::MoveForward};
            retreat.onStart = [R](game::Game& g) { R->retreating = true; R->retreatT0 = g.simSeconds(); };
            retreat.onFrame = [R, observe](game::Game& g) {
                observe(g, *R);
                wildlife::Animal* a = g.wild.byId(R->id);
                glm::vec2 away = g.playerXZ() + (g.playerXZ() - a->pos);
                g.lookAtPoint(glm::vec3(away.x, g.playerPos().y + 1.68f, away.y));
            };
            retreat.until = [R](game::Game& g) {
                wildlife::Animal* a = g.wild.byId(R->id);
                bool calm = a->brain.mode == BrainMode::Calm && a->dist.awareness == wildlife::Awareness::Calm;
                if (calm && R->recovered < 0) R->recovered = g.simSeconds() - R->retreatT0;
                return calm;
            };
            s.push_back(std::move(retreat));
            // The flock gets a quiet minute afterwards: does it re-gather?
            Step settle;
            settle.duration = species == "Mallard" ? 60.f : .1f;
            settle.render = false;
            settle.onFrame = [R, observe](game::Game& g) { observe(g, *R); };
            settle.onEnd = [R, report](game::Game&) { report(*R); };
            s.push_back(std::move(settle));
        }
    // Rendered walking passes with a raised telephoto camera: a picture at each stage of the reaction.
    if (showPasses) for (const std::string& species : speciesList) {
        auto R = std::make_shared<Run>();
        R->species = species;
        R->gait = "show";
        const std::string sp = species;
        Step setup;
        setup.duration = .1f;
        setup.render = false;
        setup.onStart = [R, sp, place](game::Game& g) {
            place(g, *R, sp);
            g.hideHud = true;
            g.rig.raised = true; g.rig.raiseAnim = 1.f; g.rig.setLens(1); g.rig.s.focal = sp == "Mallard" ? 150.f : 300.f;
        };
        s.push_back(std::move(setup));
        Step show;
        show.duration = 240.f;
        show.hold = {Action::MoveForward};
        show.onFrame = [R, observe, outDir](game::Game& g) {
            observe(g, *R);
            wildlife::Animal* a = g.wild.byId(R->id);
            const double now = g.simSeconds();
            g.lookAtPoint(glm::vec3(a->pos.x, a->y + (a->flightH > 0.f ? 1.f : .5f), a->pos.y));
            auto shot = [&](const char* tag) {
                if (R->shots.insert(tag).second) g.screenshot(outDir + "/birds_" + R->species + "_" + tag + ".png");
            };
            if (a->brain.mode == BrainMode::Calm && R->modes.empty()) shot("0_calm");
            if (a->brain.mode == BrainMode::Watching) shot("1_watching");
            if (a->brain.mode == BrainMode::Withdrawing) shot("2_withdrawing");
            if (a->brain.mode == BrainMode::Fleeing) {
                if (R->flightT0 < 0) R->flightT0 = now;
                if (now - R->flightT0 > .6) shot("3_takeoff");
                if (now - R->flightT0 > 3.5) shot("4_flight");
            }
            if (a->brain.mode == BrainMode::Recovering && R->flightT0 >= 0 && a->behaviour != Behaviour::Fly && a->behaviour != Behaviour::TakeOff) {
                if (R->landedT < 0) R->landedT = now;
                if (now - R->landedT > 1.0) shot("5_landed");
            }
        };
        show.until = [R](game::Game& g) { return R->landedT >= 0 && g.simSeconds() - R->landedT > 2.0; };
        show.onEnd = [R](game::Game&) { logInfo("BIRDS show %-9s screenshots=%zu modes=%s phases=%s", R->species.c_str(), R->shots.size(), R->modes.c_str(), R->phases.c_str()); };
        s.push_back(std::move(show));
    }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// Photography acceptance test (Sprint 3). Fires the real shutter path at each configured size, waits for the progressive job, then
// decodes the saved PNG and checks size, structure, metadata and image statistics; also invalid size, cancel, restoration of the
// live renderer, and a seam comparison of a tiled render against a single-render reference of the same instant.
static std::vector<Step> photoTestScript(const std::string& outDir, int forceBudgetMs, GLFWwindow* win) {
    struct State { int expected = 0; int stage = 0; };
    auto S = std::make_shared<State>();
    std::vector<Step> s;
    s.push_back({.3f, [forceBudgetMs](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = false; g.quality = 0; g.captureBudgetMs = float(forceBudgetMs); }, nullptr, {}, false});
    s.push_back({.3f, [](game::Game& g) {
                     auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag");
                     g.teleportNear(*a, 40.f, clearAngle(g, *a, 40.f, 1.68f, 55.f), 1.68f);
                     g.rig.raised = true; g.rig.raiseAnim = 1.f; g.rig.setLens(2); g.rig.s.focal = 600.f;
                 }, nullptr, {}, false});
    focusOn(s, nearestStag);   // F once on the stag, as a player would (there is no autofocus)
    auto verify = [outDir](game::Game& g, int resIdx) {
        g.captureEngine().flushWrites();
        const auto& ph = g.photos.back();
        const auto& want = photo::captureResolutions()[size_t(resIdx)];
        FILE* f = std::fopen(ph.filePath.c_str(), "rb");
        std::vector<uint8_t> bytes;
        if (f) { std::fseek(f, 0, SEEK_END); bytes.resize(size_t(std::ftell(f))); std::fseek(f, 0, SEEK_SET); size_t rd = std::fread(bytes.data(), 1, bytes.size(), f); (void)rd; std::fclose(f); }
        photo::PngInfo info = photo::inspectPng(bytes);
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 3);
        double mean = 0, sq = 0;
        long long black = 0, total = 0;
        if (px) {
            for (long long i = 0; i < (long long)w * h; i += 7) {
                double l = (px[3 * i] * .2126 + px[3 * i + 1] * .7152 + px[3 * i + 2] * .0722) / 255.0;
                mean += l; sq += l * l; total++;
                if (l < .01) black++;
            }
            mean /= double(std::max(total, 1LL)); sq = std::sqrt(std::max(0.0, sq / double(std::max(total, 1LL)) - mean * mean));
            stbi_image_free(px);
        }
        bool dimsOk = px && w == want.w && h == want.h && ph.width == want.w && ph.height == want.h;
        bool metaOk = info.valid && photo::findText(info, "Wildlens:Resolution") == std::to_string(want.w) + "x" + std::to_string(want.h) && !photo::findText(info, "Wildlens:Aperture").empty() &&
                      !photo::findText(info, "Wildlens:ShutterSpeed").empty() && !photo::findText(info, "Wildlens:FocalLengthMm").empty() && !photo::findText(info, "Wildlens:WorldPosition").empty() && !photo::findText(info, "Wildlens:Weather").empty() &&
                      photo::findText(info, "Wildlens:Lighting").rfind("Fixed daylight", 0) == 0 && photo::findText(info, "Wildlens:GameTime").empty();
        bool contentOk = total > 0 && mean > .03 && mean < .97 && sq > .02 && double(black) / double(std::max(total, 1LL)) < .5;
        logInfo("PHOTOTEST size=%s file=%s decoded=%dx%d dimsOk=%d pngValid=%d metadataOk=%d (%zu tEXt chunks) contentOk=%d meanLuma=%.3f stdLuma=%.3f black%%=%.1f subject=\"%s\" PNG=%.2f MB tiles=%d samples=%d "
                "captureWall=%.1fs gpuWork=%.1fs peakMem~%.0f MB",
                want.name, ph.filePath.c_str(), w, h, int(dimsOk), int(info.valid), int(metaOk), info.text.size(), int(contentOk), mean, sq, 100.0 * double(black) / double(std::max(total, 1LL)), ph.subjectName.c_str(),
                double(bytes.size()) / 1048576.0, ph.tiles, ph.subFrames, ph.captureMs / 1000.f, ph.workMs / 1000.f, ph.peakMB);
        for (auto& e : info.text) logInfo("PHOTOTEST   meta %s = %s", e.first.c_str(), e.second.c_str());
        (void)outDir;
    };
    for (int res = 0; res < 3; res++) {
        // Re-aim and focus once (F) on the stag before every shot, so each size is judged on a correctly focused frame.
        focusOn(s, nearestStag);   // F once on the stag, as a player would (there is no autofocus)
        Step fire;
        fire.duration = .1f;
        fire.render = false;
        fire.hold = {Action::ShutterFull};   // the shutter does not focus: the focus was set by F above
        fire.onStart = [S, res](game::Game& g) { g.captureResolution = res; S->expected = int(g.photos.size()) + 1; };
        s.push_back(std::move(fire));
        Step wait;
        wait.duration = 3000.f;
        wait.until = [S](game::Game& g) { return !g.captureBusy() && int(g.photos.size()) >= S->expected; };
        wait.onEnd = [verify, res](game::Game& g) { verify(g, res); };
        s.push_back(std::move(wait));
    }
    // Review screen shows the final 4K photograph.
    s.push_back({.1f, nullptr, nullptr, {Action::OpenReview}});
    s.push_back({.6f, nullptr, [outDir](game::Game& g) { g.screenshot(outDir + "/review_4k.png"); logInfo("PHOTOTEST review screen shown=%d (screen %d)", int(g.screen == game::Screen::Review), int(g.screen)); }, {}});
    s.push_back({.1f, nullptr, nullptr, {Action::OpenReview}});
    // Invalid size, cancel, and restoration of the live renderer.
    Step misc;
    misc.duration = .2f;
    misc.render = false;
    misc.onEnd = [outDir](game::Game& g) {
        auto& eng = g.captureEngine();
        photo::CaptureInput ci = g.makeCaptureInput(99);   // no such size
        ci.subFrames = 4;
        photo::Photo bad = eng.capture(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 901);
        logInfo("PHOTOTEST invalid size index 99 -> %dx%d (standard %dx%d expected)", bad.width, bad.height, photo::captureResolutions()[0].w, photo::captureResolutions()[0].h);
        ci = g.makeCaptureInput(-5);
        ci.subFrames = 4;
        photo::Photo neg = eng.capture(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 902);
        logInfo("PHOTOTEST invalid size index -5 -> %dx%d", neg.width, neg.height);
        ci = g.makeCaptureInput(2);
        ci.subFrames = 6;
        bool started = eng.begin(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 903);
        for (int i = 0; i < 3; i++) eng.step(g.renderer, g.wild, g.world.env, 1.f);
        float prog = eng.progress();
        bool startedTwice = eng.begin(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 904);   // must be refused while one is running
        eng.cancel();
        logInfo("PHOTOTEST cancel: started=%d progressBeforeCancel=%.3f secondBeginRefused=%d activeAfterCancel=%d cancelled=%d resultReady=%d", int(started), prog, int(!startedTwice), int(eng.active()), int(eng.wasCancelled()), int(eng.resultReady()));
    };
    s.push_back(std::move(misc));
    s.push_back({1.5f, nullptr, [outDir](game::Game& g) { g.hideHud = true; g.screenshot(outDir + "/live_after_cancel.png"); logInfo("PHOTOTEST live frame after cancel rendered, screenshot taken (captureBusy=%d)", int(g.captureBusy())); }, {}});
    // Seam test: the same instant as one render, and as 3 x 3 tiles of 600 x 400 plus margin.
    Step seam;
    seam.duration = .2f;
    seam.render = false;
    seam.onEnd = [outDir](game::Game& g) {
        auto& eng = g.captureEngine();
        auto guess = g.wild.saveHeadGuess();
        photo::CaptureInput ci = g.makeCaptureInput(0);
        ci.subFrames = 12;
        photo::Photo ref = eng.capture(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 910);
        g.wild.restoreHeadGuess(guess);
        ci.forceTile = 600;
        photo::Photo tiled = eng.capture(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/misc", 911);
        const int W = ref.width, H = ref.height;
        std::vector<uint8_t> a(size_t(W) * H * 4), b(size_t(W) * H * 4);
        glGetTextureImage(ref.texture->id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(a.size()), a.data());
        glGetTextureImage(tiled.texture->id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(b.size()), b.data());
        double sumAll = 0, sumSeam = 0, sumIn = 0, mx = 0;
        long long nAll = 0, nSeam = 0, nIn = 0, big = 0, bigSeam = 0;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                size_t i = (size_t(y) * W + x) * 4;
                double d = (std::abs(int(a[i]) - int(b[i])) + std::abs(int(a[i + 1]) - int(b[i + 1])) + std::abs(int(a[i + 2]) - int(b[i + 2]))) / 3.0;
                bool seamZone = false;
                for (int k = 1; k < 3; k++) { if (std::abs(x - k * 600) <= 3) seamZone = true; }
                for (int k = 1; k < 3; k++) { if (std::abs(y - k * 400) <= 3) seamZone = true; }
                sumAll += d; nAll++; mx = std::max(mx, d);
                if (d > 12) { big++; if (seamZone) bigSeam++; }
                if (seamZone) { sumSeam += d; nSeam++; } else { sumIn += d; nIn++; }
            }
        logInfo("PHOTOTEST seam: tiled(%d tiles) vs single render at %dx%d: mean|diff|=%.3f/255 interior=%.3f seamZone(+-3px)=%.3f max=%.0f pixels>12: %lld (in seam zone %lld of %lld seam pixels)", tiled.tiles, W, H, sumAll / double(nAll), sumIn / double(nIn),
                sumSeam / double(nSeam), mx, big, bigSeam, nSeam);
        eng.flushWrites();
    };
    s.push_back(std::move(seam));
    // Resize the window while a 3000 x 2000 photograph is being made. The job owns its targets, so it must finish at the right size;
    // afterwards the live view must fill the new window and the next photograph must still work.
    focusOn(s, nearestStag);   // F once on the stag, as a player would (there is no autofocus)
    {
        Step fire;
        fire.duration = .1f;
        fire.render = false;
        fire.hold = {Action::ShutterFull};   // the shutter does not focus: the focus was set by F above
        fire.onStart = [S](game::Game& g) { g.captureResolution = 1; S->expected = int(g.photos.size()) + 1; };
        s.push_back(std::move(fire));
        Step shrink;
        shrink.duration = 2.f;
        shrink.onStart = [win](game::Game&) { glfwSetWindowSize(win, 960, 560); };
        shrink.onEnd = [outDir](game::Game& g) { g.screenshot(outDir + "/capture_progress_panel.png"); logInfo("PHOTOTEST progress panel screenshot taken (captureBusy=%d, progress %.2f)", int(g.captureBusy()), g.captureProgress()); };
        s.push_back(std::move(shrink));
        Step wait;
        wait.duration = 3000.f;
        wait.until = [S](game::Game& g) { return !g.captureBusy() && int(g.photos.size()) >= S->expected; };
        wait.onEnd = [verify, win](game::Game& g) {
            int fw = 0, fh = 0;
            glfwGetFramebufferSize(win, &fw, &fh);
            logInfo("PHOTOTEST resize during capture: window now %dx%d, job finished (captureBusy=%d)", fw, fh, int(g.captureBusy()));
            verify(g, 1);
        };
        s.push_back(std::move(wait));
        s.push_back({.8f, [win](game::Game& g) { glfwSetWindowSize(win, 1280, 720); g.hideHud = true; }, nullptr, {}});
        s.push_back({.6f, nullptr, [outDir, win](game::Game& g) {
                         int fw = 0, fh = 0;
                         glfwGetFramebufferSize(win, &fw, &fh);
                         g.screenshot(outDir + "/live_after_resize.png");
                         logInfo("PHOTOTEST live view after resize back: framebuffer %dx%d", fw, fh);
                     }, {}});
    }
    // Before / after at one instant: the Sprint 2 maximum (1800 x 1200) and the 4K long edge (3840 x 2560) from the same state, so the
    // two files differ only in pixel count. The 1800 x 1200 file is what the previous pipeline produced at its largest size.
    focusOn(s, nearestStag);   // F once on the stag, as a player would (there is no autofocus)
    Step cmp;
    cmp.duration = .2f;
    cmp.render = false;
    cmp.onEnd = [outDir](game::Game& g) {
        auto& eng = g.captureEngine();
        auto guess = g.wild.saveHeadGuess();
        photo::CaptureInput a = g.makeCaptureInput(0);
        photo::Photo small = eng.capture(g.renderer, g.wild, g.world.env, g.rig, a, outDir + "/compare", 920);
        g.wild.restoreHeadGuess(guess);
        photo::CaptureInput b = g.makeCaptureInput(2);
        photo::Photo big = eng.capture(g.renderer, g.wild, g.world.env, g.rig, b, outDir + "/compare", 921);
        eng.flushWrites();
        logInfo("PHOTOTEST compare: same instant, focus %.2f m: %dx%d (%d tile, %.1fs) vs %dx%d (%d tiles, %.1fs)", g.rig.focusM, small.width, small.height, small.tiles, small.captureMs / 1000.f, big.width, big.height, big.tiles, big.captureMs / 1000.f);
    };
    s.push_back(std::move(cmp));
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// The same views at High, Medium and Low, to check that the lower presets keep the look of the glen (Sprint 2, S2-06).
static std::vector<Step> qualityCompareScript(const std::string& outDir) {
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}});
    for (int q : {3, 2, 1, 0}) {   // preset index: 3 High, 2 Medium, 1 Low, 0 Extra Low (Game::setPresetIndex)
        const char* name = q == 3 ? "high" : q == 2 ? "medium" : q == 1 ? "low" : "extralow";
        for (int view = 0; view < 2; view++) {
            Step st;
            st.duration = view == 0 ? 2.5f : 1.5f;
            st.onStart = [q, view](game::Game& g) {
                g.setPresetIndex(q);
                if (view == 0) { g.setPose(glm::vec3(-1152.f, g.world.groundHeight({-1152.f, 768.f}), 768.f), glm::radians(70.f), glm::radians(2.f)); }
                else {   // among the herd, from 60 m
                    auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind");
                    g.teleportNear(*a, 60.f, 70.f, 1.68f);
                }
            };
            st.onEnd = [outDir, name, view](game::Game& g) { g.screenshot(outDir + "/q_" + name + (view == 0 ? "_start_view.png" : "_herd_60m.png")); logInfo("shot %s view %d (internal %dx%d)", name, view, int(g.fb.x * g.renderScale + .5f), int(g.fb.y * g.renderScale + .5f)); };
            s.push_back(std::move(st));
        }
    }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
    return s;
}

// Screenshots of the navigation UI: minimap and compass marker, the full map, and a second target after moving.
static std::vector<Step> navShotsScript(const std::string& outDir) {
    std::vector<Step> s;
    auto shot = [outDir](const char* n) { return [outDir, n](game::Game& g) { g.screenshot(outDir + "/" + n + ".png"); logInfo("shot %s tracking=%s %.0f m", n, g.nav.speciesName.c_str(), g.nav.distanceM); }; };
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    s.push_back({.5f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; }, nullptr, {}});
    s.push_back({1.2f, nullptr, shot("n01_hud_minimap_compass_start"), {}});
    s.push_back({1.2f, [](game::Game& g) { auto* a = g.wild.byId(g.nav.animalId); g.lookAtPoint(glm::vec3(a->pos.x, a->y + 1.f, a->pos.y)); }, shot("n02_facing_the_target"), {}});
    s.push_back({.1f, nullptr, nullptr, tap(Action::OpenMap)});
    s.push_back({.8f, nullptr, shot("n03_full_map_open"), {}});
    s.push_back({.1f, nullptr, nullptr, tap(Action::OpenMap)});
    s.push_back({.5f, [](game::Game& g) { g.setPose(glm::vec3(-1250.f, g.world.groundHeight({-1250.f, 560.f}), 560.f), glm::radians(200.f), 0.f); g.trackObjective(4); }, nullptr, {}});
    s.push_back({1.2f, nullptr, shot("n04_minimap_after_moving_tracking_fox"), {}});
    s.push_back({.1f, nullptr, nullptr, tap(Action::OpenMap)});
    s.push_back({.8f, nullptr, shot("n05_full_map_tracking_fox"), {}});
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
    return s;
}

// Sprint 2.1 verification of the navigation UI through the real input paths: the keys T, N, X and M (as named actions), clicks on the
// map's animal markers and objective rows (a scripted mouse fed into Dear ImGui, so the real hit-testing runs), distance and bearing
// against independent calculations, an unavailable animal, and resizing the window with the map open. No operating-system input is
// generated: the window is our own and the physical keyboard and mouse are ignored by scripted runs.
static std::vector<Step> navVerifyScript(const std::string& outDir, GLFWwindow* win) {
    struct V { int pass = 0, fail = 0; };
    auto v = std::make_shared<V>();
    auto check = [v](const char* name, bool ok, const std::string& detail) {
        (ok ? v->pass : v->fail)++;
        logInfo("NAVVERIFY %-4s %-52s %s", ok ? "PASS" : "FAIL", name, detail.c_str());
    };
    auto fmt = [](const char* f, double a = 0, double b = 0, double c = 0) { char buf[200]; std::snprintf(buf, sizeof buf, f, a, b, c); return std::string(buf); };
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    // The map's layout, as drawFullMap computes it (side panel rows start at m0.y + 86 and are 26 px apart).
    struct Layout { ImVec2 m0, m1; float side; };
    auto layout = []() {
        ImVec2 D = ImGui::GetIO().DisplaySize;
        Layout L;
        L.side = std::min(D.y - 120.f, D.x * .62f);
        L.m0 = ImVec2(54.f, (D.y - L.side) * .5f + 10.f);
        L.m1 = ImVec2(L.m0.x + L.side, L.m0.y + L.side);
        return L;
    };
    auto markerPx = [layout](const glm::vec2& worldXZ) {
        Layout L = layout();
        world::MapView mv;
        mv.centreWorld = world::Reserve::centre();
        mv.centreScreen = glm::vec2((L.m0.x + L.m1.x) * .5f, (L.m0.y + L.m1.y) * .5f);
        mv.metresPerPixel = world::Reserve::width() / L.side;
        mv.rotation = 0.f;
        return mv.toScreen(worldXZ);
    };
    auto rowPx = [layout](int i) { Layout L = layout(); return glm::vec2(L.m1.x + 34.f + 40.f, L.m0.y + 86.f + 26.f * float(i) + 10.f); };
    // A click: move the pointer, press, release, each for a few frames.
    auto clickSteps = [](std::vector<Step>& s, std::function<glm::vec2(game::Game&)> where) {
        s.push_back({.1f, [where](game::Game& g) { g.scriptedMouse.active = true; g.scriptedMouse.pos = where(g); g.scriptedMouse.down = false; }, nullptr, {}});
        s.push_back({.1f, [](game::Game& g) { g.scriptedMouse.down = true; }, nullptr, {}});
        s.push_back({.1f, [](game::Game& g) { g.scriptedMouse.down = false; }, nullptr, {}});
    };
    auto sp = std::make_shared<std::vector<std::string>>();   // tracked species after each T press
    std::vector<Step> s;
    s.push_back({.5f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = false; }, nullptr, {}});
    s.push_back({.4f, nullptr, [check, fmt](game::Game& g) {
                     check("expedition starts tracking the first objective", g.nav.valid && g.trackedObjective == 0, g.nav.speciesName + fmt(" %.0f m", g.nav.distanceM));
                 }, {}});
    // T cycles the unfinished objectives and then off.
    for (int i = 0; i < 8; i++) {   // a key press needs a release in between, so every press is followed by a step with nothing held
        s.push_back({.15f, nullptr, [sp](game::Game& g) { sp->push_back(g.nav.valid ? g.nav.speciesId : std::string("(off)")); }, tap(Action::TrackNext)});
        s.push_back({.1f, nullptr, nullptr, {}});
    }
    s.push_back({.2f, nullptr, [check, sp](game::Game& g) {
                     std::string seq;
                     for (auto& x : *sp) seq += x + " ";
                     // expected: objective 1, 2, ... n-1, off, objective 0, 1, ... in order
                     std::vector<std::string> want;
                     size_t n = g.objectives.size();
                     for (size_t k = 1; k <= 8; k++) { size_t i = k % (n + 1); want.push_back(i == n ? "(off)" : g.objectives[i].speciesId); }
                     check("T cycles the objectives then off (8 presses)", want == *sp, seq);
                 }, {}});
    // N toggles the minimap orientation.
    s.push_back({.15f, nullptr, [check](game::Game& g) { check("N switches the minimap to north-up", g.minimapNorthUp, ""); }, tap(Action::MinimapMode)});
    s.push_back({.1f, nullptr, nullptr, {}});
    s.push_back({.15f, nullptr, [check](game::Game& g) { check("N switches it back to heading-up", !g.minimapNorthUp, ""); }, tap(Action::MinimapMode)});
    s.push_back({.1f, nullptr, nullptr, {}});
    // X cycles the exposure mode (camera raised).
    s.push_back({.4f, [](game::Game& g) { g.rig.raised = true; g.rig.raiseAnim = 1.f; }, nullptr, {}});
    {
        auto before = std::make_shared<int>(0);
        s.push_back({.15f, [before](game::Game& g) { *before = int(g.rig.s.mode); }, nullptr, tap(Action::ModeCycle)});
        s.push_back({.2f, nullptr, [check, before, fmt](game::Game& g) { check("X cycles the exposure mode", int(g.rig.s.mode) != *before, fmt("mode %.0f -> %.0f", *before, int(g.rig.s.mode))); }, {}});
    }
    s.push_back({.3f, [](game::Game& g) { g.rig.raised = false; g.rig.raiseAnim = 0.f; g.trackObjective(0); }, nullptr, {}});
    // Distance, bearing and the compass marker against independent calculations, facing the target and facing away.
    s.push_back({.5f, [](game::Game& g) { auto* a = g.wild.byId(g.nav.animalId); g.lookAtPoint(glm::vec3(a->pos.x, a->y + 1.f, a->pos.y)); }, [check, fmt](game::Game& g) {
                     auto* a = g.wild.byId(g.nav.animalId);
                     double d = glm::distance(g.playerXZ(), a->pos);
                     check("tracked distance equals the true distance", std::abs(g.nav.distanceM - d) < .05, fmt("shown %.2f m, true %.2f m", g.nav.distanceM, d));
                     check("compass bearing equals the true bearing", std::abs(std::remainder(g.nav.bearingDeg - world::bearingDeg(g.playerXZ(), a->pos), 360.f)) < .05, fmt("shown %.2f deg, true %.2f deg", g.nav.bearingDeg, world::bearingDeg(g.playerXZ(), a->pos)));
                     check("facing the animal puts the marker ahead (relative bearing ~ 0)", std::abs(g.nav.relativeDeg) < 1.f, fmt("%.2f deg", g.nav.relativeDeg));
                     check("marker position equals the animal's position", glm::distance(g.nav.world, a->pos) < 1e-3f, "");
                 }, {}});
    s.push_back({.5f, [](game::Game& g) { auto* a = g.wild.byId(g.nav.animalId); glm::vec2 away = g.playerXZ() + (g.playerXZ() - a->pos); g.lookAtPoint(glm::vec3(away.x, g.playerPos().y + 1.6f, away.y)); }, [check, fmt](game::Game& g) {
                     check("facing away puts the marker behind (|relative| ~ 180)", std::abs(std::abs(g.nav.relativeDeg) - 180.f) < 1.5f, fmt("%.2f deg", g.nav.relativeDeg));
                 }, {}});
    // Open the full map (M) and click a marker that is not tracked.
    auto photosBefore = std::make_shared<size_t>(0);
    s.push_back({.15f, [photosBefore](game::Game& g) { *photosBefore = g.photos.size(); }, nullptr, tap(Action::OpenMap)});
    s.push_back({.5f, nullptr, [check, outDir](game::Game& g) { check("M opens the full map", g.mapOpen, ""); g.screenshot(outDir + "/nv01_map_open.png"); }, {}});
    clickSteps(s, [markerPx](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "Fox"); return markerPx(a->pos); });
    s.push_back({.3f, nullptr, [check, fmt, outDir](game::Game& g) {
                     auto* fox = g.wild.nearest(g.playerPos(), "Fox");
                     check("clicking a fox marker tracks that animal", g.nav.valid && g.nav.animalId == fox->id, g.nav.speciesName + fmt(" %.0f m", g.nav.distanceM));
                     check("the map click did not take a photograph or raise the camera", g.photos.size() == 0 && !g.rig.raised, "");
                     g.screenshot(outDir + "/nv02_map_fox_tracked.png");
                 }, {}});
    // Click an objective row.
    clickSteps(s, [rowPx](game::Game&) { return rowPx(3); });
    s.push_back({.3f, nullptr, [check](game::Game& g) {
                     bool ok = g.objectives.size() > 3 && g.trackedObjective == 3 && g.nav.valid && g.nav.speciesId == g.objectives[3].speciesId;
                     check("clicking objective row 4 tracks it", ok, g.nav.speciesName);
                 }, {}});
    // Click an empty part of the map: nothing changes.
    auto idBefore = std::make_shared<int>(0);
    s.push_back({.1f, [idBefore](game::Game& g) { *idBefore = g.nav.animalId; }, nullptr, {}});
    clickSteps(s, [layout](game::Game&) { Layout L = layout(); return glm::vec2(L.m0.x + 6.f, L.m0.y + 6.f); });
    s.push_back({.3f, nullptr, [check, idBefore](game::Game& g) { check("clicking empty map leaves the tracked target alone", g.nav.animalId == *idBefore, ""); }, {}});
    // An animal that is not there cannot be tracked, and nothing changes.
    s.push_back({.2f, nullptr, [check, idBefore](game::Game& g) {
                     bool r = g.trackAnimal(99999);
                     check("tracking a non-existent animal is refused", !r && g.nav.animalId == *idBefore, "");
                 }, {}});
    // Resize with the map open; markers must still be where they are drawn.
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1000, 620); }, [outDir](game::Game& g) { g.screenshot(outDir + "/nv03_map_resized_1000x620.png"); }, {}});
    clickSteps(s, [markerPx](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); return markerPx(a->pos); });
    s.push_back({.3f, nullptr, [check, outDir](game::Game& g) {
                     auto* stag = g.wild.nearest(g.playerPos(), "RedDeerStag");
                     ImVec2 D = ImGui::GetIO().DisplaySize;
                     check("after resizing to 1000x620 a stag marker click tracks the stag", g.nav.valid && g.nav.animalId == stag->id, std::to_string(int(D.x)) + "x" + std::to_string(int(D.y)));
                     g.screenshot(outDir + "/nv04_map_resized_stag_tracked.png");
                 }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.5f, nullptr, [check, outDir](game::Game& g) {
                     check("Esc closes the map and returns to the field", !g.mapOpen && g.screen == game::Screen::Field, "");
                     g.screenshot(outDir + "/nv05_minimap_small_window.png");
                 }, {}});
    s.push_back({.6f, [win](game::Game&) { glfwSetWindowSize(win, 1600, 900); }, [outDir](game::Game& g) { g.screenshot(outDir + "/nv06_minimap_1600x900.png"); }, {}});
    s.push_back({.1f, nullptr, [check, v](game::Game& g) {
                     g.scriptedMouse.active = false;
                     logInfo("NAVVERIFY summary: %d passed, %d failed", v->pass, v->fail);
                     g.wantExit = true;
                 }, {}});
    return s;
}

#include "engine/scenarios/scenarios_safari.inl"   // safari sprint: --auto safari | audiotest | controlsui | movetest | navtest
#include "engine/scenarios/scenarios_focus.inl"    // manual one-shot focus (F) and photograph sharpness: --auto focustest

int main(int argc, char** argv) {
    int w = 1920, h = 1080;
    bool fullscreen = false;
    uint64_t seed = 20261108;
    std::string autoName, outDir = "evidence";
    float perfSeconds = 0;
    int photoResArg = 0;
    int qualityArg = -1;        // --quality 0|1|2: Low, Medium, High (Low is the integrated-GPU preset)
    bool resGiven = false;      // --res W H: exact window size (otherwise a normal launch opens maximized)
    bool extraLowArg = false;   // --extra-low: the Extra Low preset
    float renderScaleArg = 0;   // --render-scale S: force an internal resolution fraction (measurement)
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--res" && i + 2 < argc) { w = atoi(argv[++i]); h = atoi(argv[++i]); resGiven = true; }
        else if (a == "--quality" && i + 1 < argc) qualityArg = std::clamp(atoi(argv[++i]), 0, 2);
        else if (a == "--extra-low") { qualityArg = 0; extraLowArg = true; }   // Low at half resolution with shorter LODs and thinner grass
        else if (a == "--render-scale" && i + 1 < argc) renderScaleArg = float(atof(argv[++i]));
        else if (a == "--photo-res" && i + 1 < argc) photoResArg = atoi(argv[++i]);   // 0 standard 1800x1200, 1 high 3000x2000, 2 4K-long-edge 3840x2560
        else if (a == "--fullscreen") fullscreen = true;
        else if (a == "--seed" && i + 1 < argc) seed = strtoull(argv[++i], nullptr, 10);
        else if (a == "--auto" && i + 1 < argc) autoName = argv[++i];
        else if (a == "--out" && i + 1 < argc) outDir = argv[++i];
        else if (a == "--perf" && i + 1 < argc) perfSeconds = float(atof(argv[++i]));
    }
    std::string root = findDataRoot();
    logInit(root + "/wildlens.log");
#ifdef _WIN32
    SetUnhandledExceptionFilter(crashFilter);
#endif
    logInfo("Data root: %s", root.c_str());
#ifdef _WIN32
    gInteractive = autoName.empty() && perfSeconds <= 0;
#endif
    if (!std::filesystem::exists(root + "/assets/manifest.csv") || !std::filesystem::exists(root + "/shaders")) {
        logError("Startup failed: the data folders (assets, shaders) were not found next to the executable or in the current folder.");
        showError("WILDLENS cannot find its data folders (assets, shaders, cache).\n\nExtract the whole ZIP file first, then start wildlens.exe from the extracted WILDLENS folder.");
        return 3;
    }
    Platform platform;
    // A normal launch opens maximized: a fixed 1920 x 1080 window is taller than the usable screen of a 1080p laptop, and the taskbar
    // then covers the bottom of the viewfinder (shutter, aperture, focus readouts). Scripted runs keep their exact sizes.
    if (!platform.init(w, h, fullscreen, "WILDLENS", autoName.empty() && perfSeconds <= 0 && !resGiven)) {
        logError("Startup failed. An OpenGL 4.5 capable GPU and driver are required.");
        showError("WILDLENS could not open an OpenGL 4.5 window.\n\nUpdate the graphics driver and try again. The details are in wildlens.log, next to wildlens.exe.");
        return 1;
    }
    {
        game::Game g;
        if (!g.init(platform, root, seed, platform.framebufferSize().x, platform.framebufferSize().y, !autoName.empty())) {
            logError("Could not start: %s", g.assetError.c_str());
            showError("WILDLENS could not start: " + g.assetError + "\n\nMake sure the whole ZIP was extracted (assets, shaders and cache next to wildlens.exe). The details are in wildlens.log.");
            platform.shutdown();
            return 2;
        }
        if (qualityArg >= 0) g.quality = qualityArg;
        else if (autoName.empty() && perfSeconds <= 0) {
            // A player on an integrated Intel GPU would otherwise start on High, which measured about 4 fps on an Intel UHD: the game
            // looks frozen. Start there on Extra Low (about 40 fps on the same GPU); the menu's Quality setting still offers all four.
            const char* r = (const char*)glGetString(GL_RENDERER);
            if (r && std::strstr(r, "Intel")) {
                g.quality = 0;
                extraLowArg = true;
                logInfo("Integrated Intel GPU (%s): starting on the Extra Low preset (Quality in the menu changes it)", r);
            }
        }
        g.extraLow = extraLowArg && g.quality == 0;
        g.captureResolution = photo::clampResolutionIndex(photoResArg);
        g.renderScaleOverride = renderScaleArg;
        std::vector<Step> script;
        if (autoName == "evidence") script = evidenceScript(root + "/" + outDir, 0);
        if (autoName == "daylight") script = daylightScript(root + "/" + outDir);
        if (autoName == "route") script = routeScript();
        if (autoName == "reservetour") script = reserveTourScript(root + "/" + outDir);
        if (autoName == "tracking") script = trackingScript();
        if (autoName == "species") script = speciesScript();
        if (autoName == "birds") script = birdsScript(root + "/" + outDir);
        if (autoName == "mammals") script = birdsScript(root + "/" + outDir, {"RedDeerHind", "MountainHare", "Fox"}, false);   // same per-frame ground-contact and bounds checks for deer, hare and fox
        if (autoName == "qualitycompare") script = qualityCompareScript(root + "/" + outDir);
        if (autoName == "phototest") script = photoTestScript(root + "/" + outDir, 1500, platform.window());
        if (autoName == "navshots") script = navShotsScript(root + "/" + outDir);
        if (autoName == "navverify") script = navVerifyScript(root + "/" + outDir, platform.window());
        // Safari sprint (2026-11-16/17): the three introduced species, wildlife audio, mute, the controls panel, gaits, finding animals.
        if (autoName == "safari") script = safariScript(root + "/" + outDir);
        if (autoName == "audiotest") script = audioTestScript(root + "/" + outDir);
        if (autoName == "controlsui") script = controlsUiScript(root + "/" + outDir, &platform, platform.window());
        if (autoName == "movetest") script = moveTestScript(root + "/" + outDir);
        if (autoName == "navtest") script = navTestScript(root + "/" + outDir, platform.window());
        if (autoName == "safarispecies") script = speciesScript({"Elephant", "Zebra"}, true);                              // approach distances and reactions, over dry land
        if (autoName == "zebrapose") script = zebraPoseScript(root + "/" + outDir);                                         // the zebra frozen at chosen moments of its clips
        if (autoName == "wildlifeshots") script = wildlifeShotsScript(root + "/" + outDir);                                  // photographs of the elephant, zebra and a stag: the visual evidence
        if (autoName == "focustest") script = focusTestScript(root + "/" + outDir);                                         // F focuses once; stable; zoom; photograph sharpness at three sizes
        if (autoName == "flockflush") script = flockFlushScript();                                                        // the mallard flock leaves together once inside its (reduced) flush distance
        if (autoName == "safarimammals") script = birdsScript(root + "/" + outDir, {"Elephant", "Zebra"}, false);          // per-frame ground contact and bounds, screenshots of each stage
        if (autoName == "saferoute") script = routeScript({"Elephant", "Zebra"}, false, false);                          // A* walk to each species at walking pace
        if (autoName == "saferoute_sprint") script = routeScript({"Elephant", "Zebra"}, true, false);                   // ... and at a sprint
        if (autoName == "determinism") {
            // Same seed + same player path must give the same simulated state, regardless of rendering.
            wildlife::PlayerInfo pi;
            for (int i = 0; i < 3600; i++) {
                float s = i / 3600.f;
                glm::vec2 st = world::startPoint(), p = st + (glm::vec2(-260.f, 0.f)) * s;
                pi.pos = glm::vec3(p.x, g.world.groundHeight(p) + 1.7f, p.y);
                pi.speed = 1.75f;
                g.wild.fixedUpdate(pi, 1.f / 30.f);
            }
            logInfo("DETERMINISM hash=%llu", (unsigned long long)g.wild.stateHash());
            g.wantExit = true;
        }
        if (autoName == "behaviour") {
            // Walk at a hind until it reacts, keep walking until the herd flees, then retreat and watch it settle.
            auto report = [](game::Game& g, const char* phase) {
                auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind");
                float d = glm::distance(g.playerPos(), glm::vec3(a->pos.x, a->y, a->pos.y));
                logInfo("BEHAVIOUR %-9s d=%5.1fm level=%.2f awareness=%d state=%s speed=%.1f", phase, d, a->dist.level, int(a->dist.awareness), wildlife::behaviourLabel(a->behaviour), a->speed);
            };
            script.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); g.teleportNear(*a, 150.f, 90.f, 1.68f); }, nullptr, {}, false});
            for (int i = 0; i < 26; i++)
                script.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); g.lookAtPoint(glm::vec3(a->pos.x, a->y + 1.f, a->pos.y)); }, [report](game::Game& g) { report(g, "approach"); }, {Action::MoveForward, Action::Sprint}, false});
            std::string d2 = root + "/" + outDir;
            script.push_back({.1f, nullptr, [d2](game::Game& g) { g.screenshot(d2 + "/qa_herd_fleeing.png"); }, {}});
            for (int i = 0; i < 26; i++)
                script.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); glm::vec3 to(a->pos.x - g.playerPos().x, 0, a->pos.y - g.playerPos().z); g.lookAtPoint(g.playerPos() - to + glm::vec3(0, 1.68f, 0)); }, [report](game::Game& g) { report(g, "retreat"); }, {Action::MoveForward, Action::Sprint}, false});
            script.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
        }
        if (autoName == "flow") {
            // Walks the whole interface with the same key actions a player uses, including resize and restart.
            std::string dir = root + "/" + outDir;
            auto q = [dir](const char* n) { return [dir, n](game::Game& g) { g.screenshot(dir + "/" + n + ".png"); logInfo("flow %s screen=%d", n, int(g.screen)); }; };
            GLFWwindow* win = platform.window();
            auto tap = [](Action a) { return std::vector<Action>{a}; };
            script.push_back({1.5f, nullptr, q("flow_menu"), {}});
            script.push_back({1.f, [](game::Game& g) { g.startExpedition(0); }, q("flow_field_hud"), {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::RaiseCamera)});
            script.push_back({.5f, nullptr, nullptr, {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::ShutterFull)});
            script.push_back({.6f, nullptr, nullptr, {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::RaiseCamera)});
            script.push_back({.15f, nullptr, nullptr, {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
            script.push_back({.5f, nullptr, q("flow_pause"), {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
            script.push_back({.3f, nullptr, nullptr, {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::OpenJournal)});
            script.push_back({.5f, nullptr, q("flow_journal"), {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::OpenJournal)});
            script.push_back({.3f, nullptr, nullptr, {}});
            script.push_back({.15f, nullptr, nullptr, tap(Action::EndExpedition)});
            script.push_back({.5f, nullptr, q("flow_summary"), {}});
            script.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1100, 640); }, q("flow_resized_small"), {}});
            script.push_back({.8f, [win](game::Game& g) { glfwSetWindowSize(win, 1600, 900); g.photos.clear(); g.sighted.clear(); g.speciesBest.clear(); g.startExpedition(1); }, q("flow_restart_after_resize"), {}});
            script.push_back({.1f, nullptr, [](game::Game& g) { logInfo("flow finished, photos=%zu", g.photos.size()); g.wantExit = true; }, {}});
        }
        if (autoName == "animqa") {
            std::string dir = root + "/" + outDir;
            auto q = [dir](const char* n) { return [dir, n](game::Game& g) { g.logAnimalDiag(n); g.screenshot(dir + "/" + n + ".png"); }; };
            script.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; g.renderer.diagAnimals = true; }, nullptr, {}});
            script.push_back({1.5f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 4.5f, 90.f, 1.1f); }, q("qa_stag_pose"), {}});
            script.push_back({1.f, [](game::Game& g) { g.wild.debugBindPose = true; }, q("qa_stag_bind"), {}}); script.push_back({.6f, [](game::Game& g) { g.debugNoTaa = true; auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 4.5f, -90.f, 1.1f); }, q("qa_stag_bind_other_side"), {}}); script.push_back({.6f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 5.5f, 180.f, 2.6f); }, q("qa_stag_bind_behind"), {}});
            script.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
        }
        // Scripted runs are input-isolated and advance in fixed 1/30 s simulation steps, so a result depends only on the seed
        // and the script. Scripted photographs go to the output folder, never to the player's photos/. --perf keeps real time.
        const bool scripted = !script.empty();
        constexpr float kSimDt = 1.f / 30.f;
        std::FILE* stateLog = nullptr;
        if (scripted) {
            platform.setScriptedInput(true);
            std::filesystem::create_directories(root + "/" + outDir);
            stateLog = std::fopen((root + "/" + outDir + "/" + autoName + "_state.log").c_str(), "w");
        }
        if (!autoName.empty()) g.photoDir = root + "/" + outDir + "/photos";
        size_t stepIdx = 0;
        int stepFrame = 0, stepFrames = 0;
        bool started = false;
        std::string perfOut = root + "/" + outDir + "/perf_" + std::to_string(w) + "x" + std::to_string(h) + ".txt";
        float perfT = 0;
        bool perfStarted = false;
        double last = platform.time();
        while (!platform.shouldClose() && !g.wantExit) {
            double now = platform.time();
            float dt = float(now - last);
            last = now;
            bool render = true;
            if (scripted) dt = kSimDt;
            if (scripted && stepIdx < script.size()) {
                Step& st = script[stepIdx];
                if (!started) {
                    if (st.onStart) st.onStart(g);
                    started = true;
                    stepFrame = 0;
                    stepFrames = std::max(1, int(std::lround(st.duration / kSimDt)));
                    g.injected = st.hold;
                }
                render = st.render;
                if (st.onFrame) st.onFrame(g);
            } else {
                g.injected.clear();
            }
            g.frame(dt, render);
            if (scripted && stepIdx < script.size() && (++stepFrame >= stepFrames || (script[stepIdx].until && script[stepIdx].until(g)))) {
                if (script[stepIdx].onEnd) script[stepIdx].onEnd(g);
                g.writeSimState(stateLog, int(stepIdx), autoName.c_str());
                stepIdx++;
                started = false;
                g.injected.clear();
            }
            if (perfSeconds > 0) {
                if (!perfStarted) {
                    perfStarted = true;
                    g.startExpedition(0);
                    g.freezeWildlifePerception = true;
                    g.hideHud = true;
                    g.perfMode = false;
                }
                // A fixed, repeatable path: a slow walk across the moor, facing the herd. Warm up for 3 s.
                perfT += dt;
                if (perfT > 3.f) g.perfMode = true;
                float k = perfT / perfSeconds;
                glm::vec2 a = world::startPoint(), b = a + glm::vec2(-190.f, 10.f);
                glm::vec2 p = glm::mix(a, b, std::min(k, 1.f));
                g.setPose(glm::vec3(p.x, g.world.groundHeight(p), p.y), 0, 0);
                g.lookAtPoint(glm::vec3(world::lochCenter().x, 8.f, world::lochCenter().y));
                if (perfT > perfSeconds) {
                    auto& v = g.perfSamples;
                    std::vector<float> frames, cpu, gpu;
                    for (auto& s : v) { frames.push_back(s.frameMs); cpu.push_back(s.cpuMs); gpu.push_back(s.gpuMs); }
                    std::sort(frames.begin(), frames.end());
                    std::sort(cpu.begin(), cpu.end());
                    std::sort(gpu.begin(), gpu.end());
                    auto pct = [](std::vector<float>& x, float q) { return x.empty() ? 0.f : x[size_t(q * (x.size() - 1))]; };
                    float mean = frames.empty() ? 0.f : std::accumulate(frames.begin(), frames.end(), 0.f) / frames.size();
                    // Median of each pass over the whole run (the single last frame is too noisy on this GPU).
                    float passMed[7];
                    for (int pi = 0; pi < 7; pi++) {
                        std::vector<float> x;
                        for (auto& smp : v) x.push_back(smp.pass[pi]);
                        std::sort(x.begin(), x.end());
                        passMed[pi] = pct(x, .5f);
                    }
                    auto& t = g.renderer.timers;
                    auto& st = g.renderer.stats;
                    char buf[1024];
                    std::snprintf(buf, sizeof buf,
                                  "Resolution %dx%d (internal %dx%d), quality %s, %d shadow cascades, Clear weather in the fixed daylight, walking path toward the loch, %zu frames\n"
                                  "frame ms mean %.2f (%.1f fps) p50 %.2f p95 %.2f p99 %.2f\ncpu ms p50 %.2f p95 %.2f\ngpu ms (timer query) p50 %.2f p95 %.2f\n"
                                  "last-frame passes ms: shadow %.2f reflection %.2f prepass %.2f ssao %.2f opaque %.2f water %.2f post %.2f\n"
                                  "median passes ms: shadow %.2f reflection %.2f prepass %.2f ssao %.2f opaque %.2f water %.2f post %.2f\n"
                                  "last-frame: draws %d instances %d trees %d grass patches %d triangles %.2fM animals %d\n"
                                  "texture MB %.0f, VRAM estimate MB %.0f\n",
                                  g.fb.x, g.fb.y, int(float(g.fb.x) * g.renderScale + .5f), int(float(g.fb.y) * g.renderScale + .5f), g.quality == 0 ? (g.extraLow ? "Extra Low" : "Low") : g.quality == 1 ? "Medium" : "High", g.shadowCascades, frames.size(), mean, 1000.f / std::max(mean, .001f), pct(frames, .5f), pct(frames, .95f), pct(frames, .99f), pct(cpu, .5f), pct(cpu, .95f), pct(gpu, .5f), pct(gpu, .95f),
                                  t.shadow.ms(), t.reflection.ms(), t.prepass.ms(), t.ssao.ms(), t.opaque.ms(), t.water.ms(), t.post.ms(),
                                  passMed[0], passMed[1], passMed[2], passMed[3], passMed[4], passMed[5], passMed[6], st.drawCalls, st.instances, st.visibleTrees, st.grassPatches, st.triangles / 1e6f, st.animalsDrawn,
                                  gl::Texture::totalBytes / 1e6f, g.renderer.vramEstimate() / 1e6f);
                    logInfo("%s", buf);
                    std::filesystem::create_directories(root + "/" + outDir);
                    std::ofstream(perfOut) << buf;
                    g.wantExit = true;
                }
            }
            if (render) platform.swap();
        }
        if (stateLog) std::fclose(stateLog);
        g.shutdown();
    }
    platform.shutdown();
    return 0;
}
