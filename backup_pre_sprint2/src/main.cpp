// WILDLENS entry point. --auto <name> runs a scripted, repeatable session that presses the same named actions a
// player would, for evidence screenshots and regression checks.
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <glm/gtc/matrix_transform.hpp>
#include <numeric>
#include <string>
#include <vector>

#include "core/log.hpp"
#include "core/platform.hpp"
#include "game/game.hpp"

using namespace wl;

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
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
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

struct Step {
    float duration;
    std::function<void(game::Game&)> onStart;
    std::function<void(game::Game&)> onEnd;
    std::vector<Action> hold;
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
    // Viewfinder through the telephoto: raise, half-press to focus, frame the stag, full-press.
    s.push_back({.2f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 60.f, clearAngle(g, *a, 60.f, 1.68f, 70.f), 1.68f); g.hideHud = false; }, nullptr, {Action::RaiseCamera}});
    s.push_back({.6f, [](game::Game& g) { g.rig.s.focal = 400.f; }, nullptr, {}});
    s.push_back({2.2f, [stag](game::Game& g) { auto* a = stag(g); g.lookAtPoint(a->headPos); }, shot("05_viewfinder"), {Action::ShutterHalf}});
    s.push_back({.25f, nullptr, nullptr, {Action::ShutterFull}});
    s.push_back({.8f, nullptr, nullptr, {}});
    s.push_back({.2f, nullptr, nullptr, {Action::OpenReview}});
    s.push_back({.8f, nullptr, shot("06_photo_review"), {}});
    s.push_back({.2f, nullptr, nullptr, {Action::OpenReview}});
    s.push_back({.2f, nullptr, nullptr, {Action::RaiseCamera}});
    // Head portrait through the long prime, to show fur, eye and shallow depth of field.
    s.push_back({.25f, [stag](game::Game& g) { auto* a = stag(g); g.teleportNear(*a, 40.f, clearAngle(g, *a, 40.f, 1.68f, 55.f), 1.68f); g.rig.raised = true; g.rig.setLens(2); g.rig.s.focal = 600.f; g.hideHud = false; }, nullptr, {}});
    s.push_back({1.6f, [stag](game::Game& g) { auto* a = stag(g); g.lookAtPoint(a->headPos); }, shot("05b_viewfinder_600mm"), {Action::ShutterHalf}});
    s.push_back({.3f, nullptr, nullptr, {Action::ShutterFull}});
    s.push_back({.6f, [](game::Game& g) { g.rig.raised = false; }, nullptr, {}});
    // Heron in the shallows with the mid zoom.
    s.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "Heron"); g.hideHud = true; g.teleportNear(*a, 22.f, clearAngle(g, *a, 22.f, 1.4f, 80.f), 1.4f); }, shot("07_heron_shallows"), {}});
    // Loch view with reflection.
    s.push_back({2.f, [](game::Game& g) { shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("08_loch_reflection"), {}});
    // Time-of-day and weather states, same viewpoint.
    s.push_back({3.f, [](game::Game& g) { g.startExpedition(1); g.hideHud = true; g.freezeWildlifePerception = true; shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("09_misty_dawn"), {}});
    s.push_back({3.f, [](game::Game& g) { g.startExpedition(2); g.hideHud = true; g.freezeWildlifePerception = true; shootVista(g, 240.f, 560.f, 1.f, 12.f, 1.f); }, shot("10_overcast_rain"), {}});
    (void)presetArg;
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
    return s;
}

int main(int argc, char** argv) {
    int w = 1920, h = 1080;
    bool fullscreen = false;
    uint64_t seed = 20261108;
    std::string autoName, outDir = "evidence";
    float perfSeconds = 0;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--res" && i + 2 < argc) { w = atoi(argv[++i]); h = atoi(argv[++i]); }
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
    Platform platform;
    if (!platform.init(w, h, fullscreen, "WILDLENS")) {
        logError("Startup failed. An OpenGL 4.5 capable GPU and driver are required.");
        return 1;
    }
    {
        game::Game g;
        if (!g.init(platform, root, seed, platform.framebufferSize().x, platform.framebufferSize().y, !autoName.empty())) {
            logError("Could not start: %s", g.assetError.c_str());
            platform.shutdown();
            return 2;
        }
        std::vector<Step> script;
        if (autoName == "evidence") script = evidenceScript(root + "/" + outDir, 0);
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
            script.push_back({.2f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); g.teleportNear(*a, 150.f, 90.f, 1.68f); }, nullptr, {}});
            for (int i = 0; i < 26; i++)
                script.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); g.lookAtPoint(glm::vec3(a->pos.x, a->y + 1.f, a->pos.y)); }, [report](game::Game& g) { report(g, "approach"); }, {Action::MoveForward, Action::Sprint}});
            std::string d2 = root + "/" + outDir;
            script.push_back({.1f, nullptr, [d2](game::Game& g) { g.screenshot(d2 + "/qa_herd_fleeing.png"); }, {}});
            for (int i = 0; i < 26; i++)
                script.push_back({2.f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerHind"); glm::vec3 to(a->pos.x - g.playerPos().x, 0, a->pos.y - g.playerPos().z); g.lookAtPoint(g.playerPos() - to + glm::vec3(0, 1.68f, 0)); }, [report](game::Game& g) { report(g, "retreat"); }, {Action::MoveForward, Action::Sprint}});
            script.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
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
            auto q = [dir](const char* n) { return [dir, n](game::Game& g) { g.screenshot(dir + "/" + n + ".png"); }; };
            script.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}});
            script.push_back({1.5f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 4.5f, 90.f, 1.1f); }, q("qa_stag_pose"), {}});
            script.push_back({1.f, [](game::Game& g) { g.wild.debugBindPose = true; }, q("qa_stag_bind"), {}}); script.push_back({.6f, [](game::Game& g) { g.debugNoTaa = true; auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 4.5f, -90.f, 1.1f); }, q("qa_stag_bind_other_side"), {}}); script.push_back({.6f, [](game::Game& g) { auto* a = g.wild.nearest(g.playerPos(), "RedDeerStag"); g.teleportNear(*a, 5.5f, 180.f, 2.6f); }, q("qa_stag_bind_behind"), {}});
            script.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}});
        }
        size_t stepIdx = 0;
        float stepT = 0;
        bool started = false;
        std::string perfOut = root + "/" + outDir + "/perf_" + std::to_string(w) + "x" + std::to_string(h) + ".txt";
        float perfT = 0;
        bool perfStarted = false;
        double last = platform.time();
        while (!platform.shouldClose() && !g.wantExit) {
            double now = platform.time();
            float dt = float(now - last);
            last = now;
            if (!script.empty() && stepIdx < script.size()) {
                Step& st = script[stepIdx];
                if (!started) { if (st.onStart) st.onStart(g); started = true; stepT = 0; g.injected = st.hold; }
                stepT += dt;
            } else {
                g.injected.clear();
            }
            g.frame(dt);
            if (!script.empty() && stepIdx < script.size() && stepT >= script[stepIdx].duration) {
                if (script[stepIdx].onEnd) script[stepIdx].onEnd(g);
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
                    auto& t = g.renderer.timers;
                    auto& st = g.renderer.stats;
                    char buf[1024];
                    std::snprintf(buf, sizeof buf,
                                  "Resolution %dx%d, quality High, Golden evening, walking path toward the loch, %zu frames\n"
                                  "frame ms mean %.2f (%.1f fps) p50 %.2f p95 %.2f p99 %.2f\ncpu ms p50 %.2f p95 %.2f\ngpu ms (timer query) p50 %.2f p95 %.2f\n"
                                  "last-frame passes ms: shadow %.2f reflection %.2f prepass %.2f ssao %.2f opaque %.2f water %.2f post %.2f\n"
                                  "last-frame: draws %d instances %d trees %d grass patches %d triangles %.2fM animals %d\n"
                                  "texture MB %.0f, VRAM estimate MB %.0f\n",
                                  w, h, frames.size(), mean, 1000.f / std::max(mean, .001f), pct(frames, .5f), pct(frames, .95f), pct(frames, .99f), pct(cpu, .5f), pct(cpu, .95f), pct(gpu, .5f), pct(gpu, .95f),
                                  t.shadow.ms(), t.reflection.ms(), t.prepass.ms(), t.ssao.ms(), t.opaque.ms(), t.water.ms(), t.post.ms(), st.drawCalls, st.instances, st.visibleTrees, st.grassPatches, st.triangles / 1e6f, st.animalsDrawn,
                                  gl::Texture::totalBytes / 1e6f, g.renderer.vramEstimate() / 1e6f);
                    logInfo("%s", buf);
                    std::filesystem::create_directories(root + "/" + outDir);
                    std::ofstream(perfOut) << buf;
                    g.wantExit = true;
                }
            }
            platform.swap();
        }
        g.shutdown();
    }
    platform.shutdown();
    return 0;
}
