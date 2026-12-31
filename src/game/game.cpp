#include "engine/game.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.hpp"
#include "player/movement/gaits.hpp"

namespace wl::game {

using glm::mat4; using glm::vec2; using glm::vec3;
using wildlife::Animal;

static float haltonSeq(int i, int b) {
    float f = 1, r = 0;
    while (i > 0) { f /= b; r += f * (i % b); i /= b; }
    return r;
}

bool Game::init(Platform& platform, const std::string& dataRoot, uint64_t seed, int width, int height, bool autoMode) {
    platform_ = &platform;
    gl::setShaderDir(dataRoot + "/shaders");
    photoDir = dataRoot + "/photos";
    logInfo("OpenGL: %s | %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VENDOR));
    if (GLAD_GL_NVX_gpu_memory_info) {
        GLint total = 0, avail = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &total);
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &avail);
        logInfo("VRAM: %d MB total, %d MB currently free", total / 1024, avail / 1024);
    }
    // Driver messages: always in Debug builds, and in Release when WL_GL_DEBUG is set in the environment.
#ifdef NDEBUG
    if (std::getenv("WL_GL_DEBUG"))
#endif
        gl::enableDebugOutput();
    auto t0 = std::chrono::steady_clock::now();
    // Loading screen between the stages (see Platform::loadingFrame): keeps the window answering Windows during start-up.
    auto tStage = t0;
    auto stage = [&](const char* next, float fraction) {
        auto now = std::chrono::steady_clock::now();
        logInfo("Startup stage done in %.2f s; next: %s", std::chrono::duration<float>(now - tStage).count(), next);
        tStage = now;
        platform.loadingFrame(next, fraction);
    };
    stage("terrain", 0.05f);
    assets_ = new assets::AssetCache(dataRoot);

    std::vector<assets::ManifestEntry> manifest;
    std::string err;
    if (!assets::loadManifest(dataRoot + "/assets/manifest.csv", manifest, err)) logError("Asset manifest: %s", err.c_str());
    else logInfo("Asset manifest: %zu entries", manifest.size());

    if (!world.init(dataRoot + "/cache", dataRoot + "/assets/realworld", seed)) { assetError = "Terrain data missing: see the log."; return false; }
    stage("renderer, trees and textures", 0.3f);
    if (!renderer.init(*assets_, world)) { assetError = "Shader error: " + renderer.lastError; logError("%s", assetError.c_str()); return false; }
    stage("wildlife", 0.6f);
    if (!wild.init(*assets_, world, seed)) { assetError = "Animal assets missing. Run wl_cook. See log."; logError("%s", assetError.c_str()); return false; }
    stage("camera and sound", 0.85f);
    if (!capture_.init(renderer)) { assetError = "Capture shader failed."; return false; }
    if (!assets_->errors.empty()) { assetError = assets_->errors.front(); }
    // Sound. A player gets the real playback device. A scripted (--auto) run gets the same mixer without a device: nothing comes out of
    // the speakers while a test runs, yet every call, distance gain and the mute stage are computed exactly as in play (the mixer is
    // pumped each frame, see updateAudio). WL_AUDIO_DEVICE=1 puts a scripted run on the device too, to hear it.
    {
        const std::string clipDir = dataRoot + "/assets/audio";
        const bool device = !autoMode || std::getenv("WL_AUDIO_DEVICE");
        if (device) audio_.init(clipDir); else audio_.initOffline(clipDir);
        logInfo("Audio: %zu wildlife clips loaded%s", audio_.clips().size(), audio_.ok() ? "" : audio_.offline() ? " (no playback device: scripted run)" : " (no playback device)");
    }
    stage("map", 0.92f);
    main_.create(width, height);
    fb = {width, height};
    bakeMapTexture();

    world.env.setWeatherPreset(0);
    world.env.update(0);
    renderer.updateSky(world.env, true);

    // UI
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(platform.window(), true);
    ImGui_ImplOpenGL3_Init("#version 450");
    applyUiStyle();
    renderer.timers.init();
    stage("ready", 1.f);

    // Menu backdrop: a view along the glen.
    vec2 s = world::startPoint();
    pos_ = vec3(s.x, world.groundHeight(s), s.y);
    lookAtPoint(vec3(world::lochCenter().x, 10.f, world::lochCenter().y));
    logInfo("Startup: %.2f s, VRAM estimate %.0f MB", std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count(), renderer.vramEstimate() / 1e6f);
    return true;
}

void Game::shutdown() {
    audio_.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void Game::setPose(vec3 p, float y, float pi) {
    pos_ = p;
    yaw = y; pitch = pi;
    main_.historyValid = false;
}
void Game::lookAtPoint(vec3 target) {
    vec3 eye = pos_ + vec3(0, eyeHeight_, 0);
    vec3 d = glm::normalize(target - eye);
    yaw = std::atan2(d.x, d.z);
    pitch = std::asin(d.y);
    main_.historyValid = false;
}
void Game::teleportNear(Animal& a, float distance, float angleOffsetDeg, float eye) {
    float ang = a.yaw + glm::radians(angleOffsetDeg);
    vec2 p = a.pos + vec2(std::sin(ang), std::cos(ang)) * distance;
    p = world.pushOut(p, .5f);
    pos_ = vec3(p.x, world.groundHeight(p), p.y);
    eyeHeight_ = eye;
    lookAtPoint(a.headPos - (a.headPos - vec3(a.pos.x, a.y, a.pos.y)) * .25f);
}

void Game::buildObjectives() {
    objectives = {
        {"A red deer stag on the open moor", "RedDeerStag", "Stags keep near the hinds at this time of year. The herd grazes on the open moor north-west of the start.", 3},
        {"A hind with the herd", "RedDeerHind", "Hinds are the wariest deer. Approach downwind and crouch inside 100 m.", 3},
        {"A calf staying close to its mother", "RedDeerCalf", "Calves stay close to a hind. A long lens lets you keep your distance.", 3},
        {"A grey heron fishing", "Heron", "Watch the shallows along the loch shore. Patience gets you a strike.", 2},
        {"A red fox working the woodland edge", "Fox", "Foxes keep moving along the pines. Listen, then wait ahead of it.", 2},
        {"A mountain hare", "MountainHare", "Hares sit tight on the hummocks until you are close.", 2},
        // Introduced safari wildlife (not native to the Highlands), each in its own designated ground (world/reserve.cpp).
        {"An elephant at the loch shore (safari)", "Elephant", "Introduced safari wildlife. Elephants feed in the clearing on the western shore of the loch, a short walk east of the trailhead, and go down to the water to drink. Give them room.", 2},
        {"A zebra herd on the plain (safari)", "Zebra", "Introduced safari wildlife. Zebras graze in a herd on the open grass west of the trailhead. They bark and bolt together.", 2},
    };
}

// --- navigation: the map, and tracking an animal by its live position ------------------------------------------------
void Game::bakeMapTexture() {
    // A plan view of the reserve drawn from the same height field and cover masks the game uses: water by depth, land by cover
    // (open ground, heather, wet ground, shingle, pine wood), high ground greyer, hill shading from the north-west and contour
    // lines every 20 m (heavier every 100 m). 512 x 512 texels over 2 km = 3.9 m per texel.
    constexpr int N = 512;
    std::vector<uint8_t> px(size_t(N) * N * 4);
    const vec2 mn = world::Reserve::min();
    const float step = world::Reserve::width() / float(N);
    auto& T = world.terrain;
    auto sstep = [](float a, float b, float x) { float t = glm::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); };
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float x = mn.x + (float(i) + .5f) * step, z = mn.y + (float(j) + .5f) * step;
            float h = T.heightAt(x, z);
            vec3 c;
            if (h < 0.f) {
                c = glm::mix(vec3(.36f, .56f, .68f), vec3(.12f, .25f, .42f), glm::clamp(-h / 14.f, 0.f, 1.f));
            } else {
                glm::vec4 m = T.maskAt(x, z);   // r pine wood, g heather, b wet ground, a shore
                c = glm::mix(vec3(.64f, .62f, .40f), vec3(.57f, .46f, .43f), m.g);
                c = glm::mix(c, vec3(.46f, .54f, .42f), m.b * .6f);
                c = glm::mix(c, vec3(.80f, .76f, .60f), m.a * .65f);
                c = glm::mix(c, vec3(.20f, .37f, .23f), m.r);
                c = glm::mix(c, vec3(.58f, .55f, .50f), sstep(230.f, 380.f, h) * .7f);
            }
            float hx = T.heightAt(x + step, z) - T.heightAt(x - step, z), hz = T.heightAt(x, z + step) - T.heightAt(x, z - step);
            float shade = glm::clamp(glm::dot(glm::normalize(vec3(-hx, 2.f * step, -hz)), glm::normalize(vec3(-.6f, .75f, -.6f))), 0.f, 1.f);
            c *= .62f + .62f * shade;
            if (h > .5f) {
                float hr = T.heightAt(x + step, z), hd = T.heightAt(x, z + step);
                auto crosses = [&](float iv) { return std::floor(h / iv) != std::floor(hr / iv) || std::floor(h / iv) != std::floor(hd / iv); };
                if (crosses(100.f)) c *= .62f; else if (crosses(20.f)) c *= .85f;
            }
            c = glm::clamp(c, vec3(0.f), vec3(1.f));
            uint8_t* o = &px[(size_t(j) * N + size_t(i)) * 4];
            o[0] = uint8_t(c.r * 255.f); o[1] = uint8_t(c.g * 255.f); o[2] = uint8_t(c.b * 255.f); o[3] = 255;
        }
    mapTex.create2D(GL_RGBA8, N, N, 1);
    glTextureSubImage2D(mapTex.id, 0, 0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    mapTex.params(GL_LINEAR, GL_LINEAR);
}

// Quality presets. Low is the target for integrated GPUs such as Intel UHD, where the shadow pass and the full-resolution
// opaque pass dominate: it renders at 2/3 of the window's resolution (720p in a 1080p window) and upsamples, draws two shadow
// cascades instead of four, and keeps the existing Low gating (no planar reflection, no SSAO, no fur shells, thin grass).
void Game::applyQuality() {
    switch (quality) {
        case 0: renderScale = extraLow ? .5f : 2.f / 3.f; shadowCascades = 2; break;
        case 1: renderScale = .85f; shadowCascades = 3; break;
        default: renderScale = 1.f; shadowCascades = 4; break;
    }
    if (renderScaleOverride > 0.f) renderScale = std::clamp(renderScaleOverride, .25f, 1.f);
    appliedQuality_ = quality;
    appliedExtraLow_ = extraLow;
    resizeTargets();
    logInfo("Quality %d%s: render scale %.2f (%dx%d internal in a %dx%d window), %d shadow cascades", quality, quality == 0 && extraLow ? " (Extra Low)" : "", renderScale, main_.w, main_.h, fb.x, fb.y, shadowCascades);
}
void Game::resizeTargets() {
    int w = std::max(2, int(float(fb.x) * renderScale + .5f)), h = std::max(2, int(float(fb.y) * renderScale + .5f));
    if (w != main_.w || h != main_.h) main_.create(w, h);
}

void Game::toggleMap() {
    mapOpen = !mapOpen;
    if (mapOpen) rig.raised = false;          // lower the camera to read the map
    platform_->setMouseCaptured(!mapOpen);    // the map is clickable, so the cursor is free while it is open
}

void Game::clearTracking() {
    trackedViaNearest_ = false;
    trackedId = 0;
    trackedObjective = -1;
    trackedSpecies_.clear();
    nav = NavMarker{};
}

bool Game::trackAnimal(int id) {
    wildlife::Animal* a = wild.byId(id);
    if (!a) {
        hint("That animal is not available to track.");
        return false;
    }
    trackedViaNearest_ = false;
    trackedId = id;
    trackedSpecies_ = a->sp->id;
    trackedObjective = -1;
    for (size_t i = 0; i < objectives.size(); i++) if (objectives[i].speciesId == trackedSpecies_ && !objectives[i].done) { trackedObjective = int(i); break; }
    updateTracking();
    hint("Tracking the " + a->sp->name + ". It is marked on the minimap, the map (M) and the compass.");
    return true;
}

void Game::trackObjective(int index) {
    if (index < 0 || index >= int(objectives.size())) { clearTracking(); return; }
    wildlife::Animal* a = wild.nearest(pos_, objectives[size_t(index)].speciesId);
    if (!a) { clearTracking(); hint("No " + objectives[size_t(index)].title + " to track."); return; }
    trackedViaNearest_ = false;
    trackedId = a->id;
    trackedSpecies_ = a->sp->id;
    trackedObjective = index;
    updateTracking();
    hint("Tracking: " + objectives[size_t(index)].title + ". The marker follows it. T switches target, M opens the map.", 7.f);
}

void Game::cycleTracking() {
    const int n = int(objectives.size());
    if (n == 0) return;
    int next = -1;
    for (int i = trackedObjective + 1; i < n; i++) if (!objectives[size_t(i)].done) { next = i; break; }
    if (next < 0 && trackedObjective >= 0) { clearTracking(); hint("Tracking off. Press T to track an objective."); return; }
    if (next < 0) next = 0;   // every objective is done: let the player track any species
    trackObjective(next);
}

void Game::updateTracking() {
    nav = NavMarker{};
    if (!trackedId) return;
    wildlife::Animal* a = wild.byId(trackedId);
    if (!a) {
        // The animal is no longer available: follow the nearest of its species, or stop cleanly.
        wildlife::Animal* f = trackedSpecies_.empty() ? nullptr : wild.nearest(pos_, trackedSpecies_);
        if (!f) { std::string what = trackedSpecies_; clearTracking(); hint("Lost track of the " + what + ".", 5.f); return; }
        trackedId = f->id;
        a = f;
        hint("Switched to the nearest " + f->sp->name + ".");
    }
    nav.valid = true;
    nav.animalId = a->id;
    nav.speciesId = a->sp->id;
    nav.speciesName = a->sp->name;
    nav.world = a->pos;   // the animal's own position, not a copy that could go stale
    nav.distanceM = world::horizontalDistance(playerXZ(), a->pos);
    nav.bearingDeg = world::bearingDeg(playerXZ(), a->pos);
    nav.relativeDeg = world::relativeBearingDeg(yaw, playerXZ(), a->pos);
}

std::vector<AnimalPoint> Game::animalPoints() {
    std::vector<AnimalPoint> v;
    v.reserve(wild.animals().size());
    for (const Animal& a : wild.animals()) v.push_back({a.id, a.sp->id, a.sp->name, a.pos});
    return v;
}

void Game::refreshNearby() { nearby_ = nearbyGroups(animalPoints(), playerXZ(), yaw, kNearbyRangeM, 6); }

// G: the nearest species of animal, then (pressed again) the next nearest, wrapping round; each press tracks the nearest member of that species.
// If the current target came from somewhere else (T, the map, the start of the expedition), the first press goes to the nearest animal.
void Game::trackNearest() {
    const auto list = nearestPerSpecies(animalPoints(), playerXZ(), yaw);
    const NearbyEntry* e = nextAfter(list, trackedId && trackedViaNearest_ ? trackedSpecies_ : std::string());
    if (!e) { hint("There are no animals to find."); return; }
    if (!trackAnimal(e->nearestId)) return;
    trackedViaNearest_ = true;
    hint("Tracking the nearest " + e->group + ": " + nearbyRowText(*e) + ". Press G again for the next nearest.", 7.f);
}

void Game::setControlsOpen(bool open) {
    if (open == controlsOpen) return;
    if (open && capture_.active()) return;   // a photograph is developing: leave it alone
    controlsOpen = open;
    controlsJustOpened = open;
    controlsScroll = -1.f;
    if (screen == Screen::Field) platform_->setMouseCaptured(!open && !mapOpen);   // reading the panel needs the cursor
}

void Game::toggleMute() {
    const bool m = audio_.toggleMute();
    hint(m ? "Sound off. Press K or click the speaker to turn it back on." : "Sound on.", 3.5f);
    logInfo("Sound %s", m ? "muted" : "unmuted");
}

void Game::startExpedition(int p) {
    preset = p;
    world.env.setWeatherPreset(p);
    world.env.update(0);
    renderer.updateSky(world.env, true);
    buildObjectives();
    vec2 s = world::startPoint();
    pos_ = vec3(s.x, world.groundHeight(s), s.y);
    eyeHeight_ = 1.68f;
    // Face the glen and the loch.
    lookAtPoint(vec3(world::lochCenter().x, 12.f, world::lochCenter().y));
    rig = photo::CameraRig();
    screen = Screen::Field;
    expeditionStart = simTime_;
    platform_->setMouseCaptured(true);
    mapOpen = false;
    clearTracking();
    trackObjective(0);   // start with a destination: the first objective, marked on the minimap and the compass
    hint("Follow the marker on the minimap and compass to the red deer. Right-click raises the camera, M opens the map, T changes target.", 10.f);
}

void Game::hint(const std::string& text, float seconds) { hintText = text; hintTimer = seconds; }

void Game::updatePlayer(const Input& in, float dt) {
    if (platform_->mouseCaptured()) {
        float zoomDiv = rig.raised ? std::max(1.f, glm::radians(60.f) / rig.fovY()) : 1.f;
        yaw -= in.mouseDelta.x * platform_->mouseSensitivity / zoomDiv;
        pitch -= in.mouseDelta.y * platform_->mouseSensitivity / zoomDiv;
        pitch = std::clamp(pitch, -1.45f, 1.45f);
    }
    crouched = in.down[int(Action::Crouch)];
    vec2 fwd(std::sin(yaw), std::cos(yaw)), right(-fwd.y, fwd.x);
    vec2 wish(0);
    if (in.down[int(Action::MoveForward)]) wish += fwd;
    if (in.down[int(Action::MoveBack)]) wish -= fwd;
    if (in.down[int(Action::MoveRight)]) wish += right;
    if (in.down[int(Action::MoveLeft)]) wish -= right;
    if (glm::length(wish) > .001f) wish = glm::normalize(wish);
    // Walking pace, or a run while Shift is held (W + Shift); crouching and the raised camera are the slow, quiet gaits (game/gaits.hpp).
    sprinting = !crouched && !rig.raised && in.down[int(Action::Sprint)] && glm::length(wish) > .001f;
    const float maxSpeed = gait::maxSpeed(crouched, rig.raised, in.down[int(Action::Sprint)]);
    vec2 target = wish * maxSpeed;
    vel_ += (target - vel_) * std::min(1.f, dt * gait::kAccel);   // eases in and out: no jolt when Shift goes down or comes up
    const vec2 p(pos_.x, pos_.z);
    // The frame's movement is taken in steps of at most 0.3 m, each with the full set of checks, so that a run (or one slow
    // frame) can never carry the walker through a tree trunk, across a strip of deep water or over a rock step in a single
    // jump. At walking and crouching pace this is one step, exactly as before.
    const int steps = gait::subSteps(glm::length(vel_) * dt);
    vec2 next = p;
    bool atEdge = false;
    for (int i = 0; i < steps; i++) {
        vec2 q = next + vel_ * (dt / float(steps));
        // Keep out of deep water and off near-vertical ground.
        float h = world.groundHeight(q);
        if (h < -.7f || world.terrain.slopeAt(q.x, q.y) > .55f) q = next;
        q = world.pushOut(q, .35f);
        // The playable reserve is a 2 km x 2 km window; the player cannot cross its edge.
        vec2 inside = world::Reserve::clamp(q, world::kPlayerInset);
        atEdge |= inside != q;
        next = inside;
    }
    if (atEdge && hintTimer <= 0.f) hint("That is the edge of the reserve. Turn back toward the glen.", 4.f);
    speed_ = glm::length(next - p) / std::max(dt, 1e-4f);
    pos_.x = next.x; pos_.z = next.y;
    float gy = world.groundHeight(next);
    pos_.y += (gy - pos_.y) * std::min(1.f, dt * 12.f);
    float eyeT = crouched ? .95f : 1.68f;
    eyeHeight_ += (eyeT - eyeHeight_) * std::min(1.f, dt * 7.f);
    // Footsteps and soft head-bob: disabled while looking through the camera.
    stepDist_ += speed_ * dt;
    const float stride = gait::stride(crouched, speed_);   // longer strides at a run: the cadence stays that of a person
    if (stepDist_ > stride) {
        stepDist_ = 0;
        stepCount_++;
        float g = std::min(1.f, speed_ / 3.f) * .35f + .08f;
        audio_.play(audio::Oneshot::Footstep, crouched ? g * .35f : g, (stepCount_ & 1) ? -.12f : .12f);
    }
    bob_ += speed_ * dt * 6.2831853f / stride;   // one bob per footstep
}

photo::CaptureInput Game::makeCaptureInput(int resolution, int forceTile) {
    photo::CaptureInput ci;
    ci.pos = camPos_;
    ci.yaw = yaw;
    ci.pitch = pitch;
    ci.braced = crouched;
    ci.simTime = simTime_;
    ci.frameExtra = accumulator_;
    // Wide apertures and long exposures need more samples to converge.
    float D = photo::apertureDiameterM(rig.s.focal, rig.aperture());
    ci.subFrames = quality >= 2 ? (D > .03f || rig.shutter() > 1 / 60.f ? 64 : 40) : 24;
    ci.resolution = resolution;
    ci.forceTile = forceTile;
    ci.weather = world::Environment::weatherName(preset);
    ci.version = "WILDLENS 0.3 (Sprint 3)";
    return ci;
}

// The shutter fires: snapshot the instant, then render it over the next frames (see PhotoCapture). The simulation is held
// still meanwhile, so the photograph is of this moment however long it takes.
void Game::takePhoto() {
    if (capture_.active()) return;
    audio_.play(audio::Oneshot::Shutter, .8f);
    photo::CaptureInput ci = makeCaptureInput(captureResolution);
    if (!capture_.begin(renderer, wild, world.env, rig, ci, photoDir, ++photoCounter_)) return;
    captureStartPending_ = true;   // keep this frame's picture as the backdrop
    captureClock_ = 0;
    captureFlash = 1.f;
    hint("Capturing... Esc cancels.", 2.f);
}

void Game::freezeFramebuffer() {
    if (freezeTex.w != fb.x || freezeTex.h != fb.y) freezeTex.create2D(GL_RGBA8, fb.x, fb.y);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glCopyTextureSubImage2D(freezeTex.id, 0, 0, 0, 0, 0, fb.x, fb.y);
    freezeTex.params(GL_LINEAR, GL_LINEAR);
    freezeReady = true;
}

void Game::cancelCapture() {
    if (!capture_.active()) return;
    capture_.cancel();
    freezeReady = false;
    main_.historyValid = false;
    hint("Photograph cancelled. No frame was saved.", 3.f);
}

// One frame while a photograph is rendering: advance the job a bounded amount, keep the UI alive, allow cancelling.
void Game::updateCapture(const Input& in, float dt) {
    captureClock_ += double(dt);
    if (in.pressed[int(Action::Pause)]) { cancelCapture(); return; }
    capture_.step(renderer, wild, world.env, captureBudgetMs);
    if (!capture_.active()) finishCapture();
}

void Game::finishCapture() {
    freezeReady = false;
    main_.historyValid = false;
    if (capture_.resultReady()) {
        auto ph = capture_.takeResult();
        updateObjectives(ph);
        photos.push_back(std::move(ph));
        // Keep GPU copies of the newest photographs within a memory budget (a 4K frame is about 52 MB with mips); files stay on disk.
        size_t budget = 400u << 20, used = 0;
        for (size_t i = photos.size(); i-- > 0;) {
            if (!photos[i].texture) continue;
            used += photos[i].texture->bytes;
            if (used > budget && i + 1 < photos.size()) photos[i].texture.reset();
        }
        reviewIndex = int(photos.size()) - 1;
        captureFlash = 1.f;
        const auto& last = photos.back();
        hint(last.subjectName.empty() ? std::string("Frame ") + std::to_string(last.number) + " saved." : std::string("Frame ") + std::to_string(last.number) + ": " + last.subjectName + ", " + std::to_string(last.eval.stars) + " stars. Press Tab to review.", 3.5f);
    } else if (capture_.wasFailed()) {
        hint("The photograph could not be made (not enough memory). Try a smaller photo size.", 5.f);
    } else if (capture_.wasCancelled()) {
        hint("Photograph cancelled. No frame was saved.", 3.f);
    }
}

void Game::updateObjectives(const photo::Photo& p) {
    if (p.subjectSpeciesId.empty()) return;
    sighted[p.subjectSpeciesId] = true;
    int& best = speciesBest[p.subjectSpeciesId];
    best = std::max(best, p.eval.overall);
    for (auto& o : objectives) {
        if (o.speciesId != p.subjectSpeciesId) continue;
        o.bestScore = std::max(o.bestScore, p.eval.overall);
        if (p.eval.stars >= o.minStars && !o.done) {
            o.done = true;
            hint("Objective complete: " + o.title, 5.f);
            if (trackedObjective == int(&o - objectives.data())) cycleTracking();   // on to the next unfinished objective
        }
    }
}

void Game::updateAudio(float dt, const Input&) {
    auto& s = audio_.state;
    s.wind.store(.12f + world.env.windStrength * .7f);
    s.rain.store(world.env.rain);
    float dToWater = 1e9f;
    for (float a = 0; a < 6.28f; a += .78f)
        for (float r : {6.f, 14.f, 26.f, 46.f}) {
            vec2 q = vec2(pos_.x, pos_.z) + vec2(std::cos(a), std::sin(a)) * r;
            if (world.groundHeight(q) < 0.f) dToWater = std::min(dToWater, r);
        }
    s.water.store(dToWater < 1e8f ? std::clamp(1.f - dToWater / 50.f, 0.f, 1.f) * .5f : 0.f);
    s.rustle.store(std::min(1.f, speed_ / 3.f));
    // Where the photographer's ears are, for distance and stereo placement of everything that has a position.
    const vec3 ear = pos_ + vec3(0, eyeHeight_, 0);
    audio_.setListener(ear, yaw);
    // Proximity wildlife calls: each animal calls from where it stands while the photographer is near (see updateWildlifeCalls).
    updateWildlifeCalls(dt);
    // A curlew now and then, far off to one side: the glen is never completely still. Recorded, positioned like any other call.
    callTimer_ -= dt;
    if (callTimer_ <= 0) {
        callTimer_ = ambientRng_.range(35.f, 80.f);
        const int clip = audio_.findClip("ambient_curlew");
        if (clip >= 0) {
            const float ang = ambientRng_.range(0.f, 6.2831853f), r = ambientRng_.range(220.f, 340.f);
            audio::ClipPlay p;
            p.clip = clip;
            p.pos = ear + vec3(std::sin(ang) * r, 18.f, std::cos(ang) * r);
            p.maxDist = 460.f; p.refDist = 20.f; p.rolloff = 1.f;
            p.gainDb = -3.f; p.pitchSt = ambientRng_.range(-.7f, .7f);
            audio_.playClip(p);
        }
    }
}

// Does rising ground stand between the photographer's ears and the animal? 0 clear .. 1 well blocked: a hill in between muffles a call.
static float terrainOcclusion(world::World& w, vec3 from, vec3 to) {
    const float dist = glm::length(to - from);
    const int n = std::clamp(int(dist / 6.f), 4, 80);
    float rise = 0.f;
    for (int i = 1; i < n; i++) {
        const vec3 q = glm::mix(from, to, float(i) / float(n));
        rise = std::max(rise, w.groundHeight(vec2(q.x, q.z)) - q.y);   // how far the ground stands above the straight line
    }
    return std::clamp(rise / 6.f, 0.f, 1.f);
}

// Wildlife calls, tied to the animals themselves. Each animal has a scheduler (audio/calls.hpp): it calls only while the photographer
// is within its range, at its own pace, and may call at the moment it notices the photographer (alert) or bolts (alarm). The call is a
// recording, started at the animal's head, then moved with it while it plays; the mixer sets loudness from the distance, places it
// left or right of the view, and dulls it with distance and with terrain in the way.
void Game::updateWildlifeCalls(float dt) {
    auto& list = wild.animals();
    if (callSched_.size() != list.size()) {
        callSched_.clear();
        callVoice_.assign(list.size(), audio::ClipHandle{});
        lastClip_.assign(list.size(), -1);
        for (size_t i = 0; i < list.size(); i++) callSched_.emplace_back(0x9E3779B97F4A7C15ull * (uint64_t(i) + 1u) + 17u, audio::callProfileFor(list[i].sp->id));
    }
    const vec3 ear = pos_ + vec3(0, eyeHeight_, 0);
    for (size_t i = 0; i < list.size(); i++) {
        Animal& a = list[i];
        const audio::CallProfile& pr = audio::callProfileFor(a.sp->id);
        if (!pr.calls) continue;
        const vec3 mouth = a.poseValid ? a.headPos : vec3(a.pos.x, a.y + 1.f, a.pos.y);
        const float dist = glm::distance(ear, mouth);
        if (callVoice_[i].valid()) {
            if (audio_.clipPlaying(callVoice_[i])) audio_.moveClip(callVoice_[i], mouth, dist < pr.audibleRange ? terrainOcclusion(world, ear, mouth) : 0.f);
            else callVoice_[i] = audio::ClipHandle{};
        }
        int mood = 0;   // 0 calm, 1 alert (watching or withdrawing), 2 alarm (running, flushed)
        if (a.brain.mode == wildlife::BrainMode::Watching || a.brain.mode == wildlife::BrainMode::Withdrawing || a.dist.awareness == wildlife::Awareness::Alert) mood = 1;
        if (a.brain.mode == wildlife::BrainMode::Fleeing || a.dist.awareness == wildlife::Awareness::Flee) mood = 2;
        const audio::CallDecision dec = callSched_[i].update(dt, dist, mood);
        if (!dec.call || callVoice_[i].valid()) continue;   // nothing to say, or still saying it
        const int clip = audio::selectClip(audio_.clips(), a.sp->id, dec.kind, dec.pick, lastClip_[i]);
        if (clip < 0) continue;
        audio::ClipPlay p;
        p.clip = clip;
        p.pos = mouth;
        p.gainDb = pr.gainDb + dec.gainDb;
        p.pitchSt = dec.pitchSt;
        p.maxDist = pr.audibleRange; p.refDist = pr.refDist; p.rolloff = pr.rolloff;
        p.occlusion = terrainOcclusion(world, ear, mouth);
        const audio::ClipHandle h = audio_.playClip(p);
        if (!h.valid()) continue;   // every voice is busy: this call is dropped
        callVoice_[i] = h;
        lastClip_[i] = clip;
        callLog.played++;
        callLog.bySpecies[a.sp->id]++;
        if (dec.kind == audio::CallKind::Alert) callLog.alerts++;
        if (dec.kind == audio::CallKind::Alarm) callLog.alarms++;
        callLog.lastSpecies = a.sp->id;
        callLog.lastClip = audio_.clips()[size_t(clip)].id;
        callLog.lastDistance = dist;
        logInfo("Call: %s (animal %d) %s '%s' at %.0f m, pitch %+.1f st, %+.1f dB, occlusion %.2f%s", a.sp->id.c_str(), a.id, audio::callKindName(dec.kind), callLog.lastClip.c_str(), dist, dec.pitchSt, p.gainDb, p.occlusion, audio_.muted() ? " (muted)" : "");
    }
}

void Game::updateField(const Input& inRaw, float dt) {
    // While the map is open the mouse belongs to the map: a click must not take a photograph or raise the camera.
    Input in = inRaw;
    if (mapOpen) {
        for (Action a : {Action::ShutterFull, Action::RaiseCamera}) in.down[int(a)] = in.pressed[int(a)] = in.released[int(a)] = false;
        in.scroll = 0.f;
    }
    if (in.pressed[int(Action::OpenMap)]) toggleMap();
    if (in.pressed[int(Action::TrackNext)]) cycleTracking();
    if (in.pressed[int(Action::TrackNearest)]) trackNearest();
    if (in.pressed[int(Action::PhotoSize)]) {
        captureResolution = (captureResolution + 1) % int(photo::captureResolutions().size());
        hint(std::string("Photo size: ") + photo::captureResolutions()[size_t(captureResolution)].name + (captureResolution > 0 ? " (takes longer to develop)" : ""), 3.f);
    }
    if (in.pressed[int(Action::MinimapMode)]) {
        minimapNorthUp = !minimapNorthUp;
        hint(minimapNorthUp ? "Minimap: north is up." : "Minimap: the way you face is up.", 3.f);
    }
    updatePlayer(in, dt);
    // Fixed-step simulation keeps behaviour deterministic and frame-rate independent.
    world.env.update(dt);   // weather motion only: the daylight is fixed
    const float step = 1.f / 30.f;
    accumulator_ += dt;
    wildlife::PlayerInfo pi;
    pi.pos = pos_ + vec3(0, eyeHeight_, 0);
    pi.speed = freezeWildlifePerception ? 0.f : gait::perceivedSpeed(speed_);   // how loud the gait is, not how fast (game/gaits.hpp)
    pi.crouched = crouched;
    if (freezeWildlifePerception) pi.pos = vec3(1e6f);
    int guard = 0;
    while (accumulator_ >= step && guard++ < 8) {
        wild.fixedUpdate(pi, step);
        simTime_ += step;
        accumulator_ -= step;
    }
    updateTracking();   // the marker is the animal's position as of this frame
    if ((nearbyTimer_ -= dt) <= 0.f) { nearbyTimer_ = .25f; refreshNearby(); }   // the "nearby wildlife" list: a few times a second is plenty
    // Focus is manual (F, one shot). The depth under the reticle (the centre of the 3:2 frame) is read back each frame the camera is
    // up, a small asynchronous read; the rig looks at it only on the frame F is pressed, so nothing here focuses the camera by itself.
    const vec2 uv = rig.reticleUv();
    const float aspectVF = 1.5f, fbAspect = float(fb.x) / fb.y;
    const vec2 probe((uv.x - .5f) * aspectVF / fbAspect + .5f, uv.y);
    if (rig.raised) renderer.requestDepthProbe(main_, probe, .12f);
    const photo::FocusState prev = rig.focus;
    rig.update(in, dt, autoEv, renderer.probedDistance(), crouched);
    if (rig.focus == photo::FocusState::Locked && prev != photo::FocusState::Locked) audio_.play(audio::Oneshot::AfBeep, .45f);   // the focus-confirm beep
    if (rig.focus == photo::FocusState::Failed && prev != photo::FocusState::Failed) hint(rig.focusTooClose ? "Too close to focus with this lens." : "Nothing to focus on there. Put the reticle on a subject and press F.", 2.5f);
    if (rig.shutterReleaseEvent) takePhoto();
    if (in.pressed[int(Action::OpenReview)]) {
        if (!photos.empty()) { screen = Screen::Review; platform_->setMouseCaptured(false); }
        else hint("No frames yet. Raise the camera with right-click, then click to shoot.");
    }
    if (in.pressed[int(Action::OpenJournal)]) { screen = Screen::Journal; platform_->setMouseCaptured(false); }
    if (in.pressed[int(Action::Pause)]) {
        if (mapOpen) toggleMap();   // Esc closes the map first
        else { screen = Screen::Pause; platform_->setMouseCaptured(false); }
    }
    if (in.pressed[int(Action::EndExpedition)]) { screen = Screen::Summary; platform_->setMouseCaptured(false); }
}

void Game::renderField(float dt) {
    // Exposure: manual through the camera; a smooth auto-exposure otherwise.
    float H;
    if (rig.raiseAnim > .5f) {
        H = rig.preExposure();
    } else {
        H = photo::exposureH(displayedEv);
    }
    autoEv = renderer.meterEv100();
    float k = 1.f - std::exp(-dt * 1.4f);
    displayedEv += (autoEv - displayedEv) * k;

    float t = rig.raiseAnim;
    float fovCam = rig.fovY();
    float fovY = glm::mix(glm::radians(60.f), fovCam, glm::smoothstep(.0f, 1.f, t));
    float aspect = float(fb.x) / fb.y;
    float nearZ = .12f;

    // Eye position, handheld sway only through the viewfinder.
    float bobAmp = rig.raised ? 0.f : gait::bobAmplitude(speed_);
    camPos_ = pos_ + vec3(0, eyeHeight_ + std::sin(bob_) * bobAmp, 0);
    vec2 sw = t > .5f ? rig.swayAt(simTime_, crouched) : vec2(0);
    float y2 = yaw + sw.x, p2 = pitch + sw.y;
    vec3 f(std::sin(y2) * std::cos(p2), std::sin(p2), std::cos(y2) * std::cos(p2));
    view_ = glm::lookAtRH(camPos_, camPos_ + f, vec3(0, 1, 0));

    mat4 proj = render::reversedInfinitePerspective(fovY, aspect, nearZ);
    mat4 jittered = proj;
    frameIndex_++;
    vec2 jit(haltonSeq((frameIndex_ % 16) + 1, 2) - .5f, haltonSeq((frameIndex_ % 16) + 1, 3) - .5f);
    jittered[2][0] += jit.x * 2.f / float(main_.w);   // TAA jitter in pixels of the internal buffer
    jittered[2][1] += jit.y * 2.f / float(main_.h);

    render::Camera cam;
    cam.pos = camPos_;
    cam.view = view_;
    cam.proj = jittered;
    cam.projNoJitter = proj;
    cam.nearZ = nearZ;
    cam.fovY = fovY;
    cam.preExposure = H;
    cam.frameIndex = float(frameIndex_);
    cam.prevViewProj = prevVP_;
    prevVP_ = proj * view_;

    float zoom = glm::radians(50.f) / fovY;
    wild.buildFrame(accumulator_, camPos_, zoom);
    renderer.beginFrame();
    renderer.uploadPoses(wild.palette());
    renderer.updateSky(world.env, false);

    render::RenderOptions opt;
    opt.quality = quality;
    opt.extraLow = extraLow;
    opt.shadowCascades = shadowCascades;
    opt.lensCascades = t > .5f;
    opt.grassClearRadius = t > .5f ? 3.6f : 0.f;
    opt.focusM = rig.focusM;
    opt.reflection = quality >= 1;
    opt.particles = true;
    opt.ssao = quality >= 1;
    renderer.renderScene(cam, main_, world.env, wild.draws(), opt);
    renderer.updateMeter(main_, H);
    renderer.stats.animalsDrawn = int(wild.draws().size());

    render::Renderer::PostParams pp;
    pp.taa = !debugNoTaa;
    pp.time = float(simTime_);
    pp.bloom = .035f;
    if (t > .5f) {
        float focal = rig.s.focal, n = rig.aperture(), s1 = rig.focusM * 1000.f;
        pp.dof = true;
        pp.sharpen = 0.f;   // the viewfinder shows the focus as it is: sharpening would hide a missed focus
        pp.focusM = rig.focusM;
        pp.cocScale = focal * focal / (n * std::max(s1 - focal, 1.f)) * s1 * 1e-3f / photo::kSensorH * float(main_.h);
        pp.maxCocPx = 42.f;
        pp.wbGains = photo::whiteBalanceGains(rig.s.wbKelvin);
        pp.clipWarn = rig.s.clipWarn;
        pp.noiseSigma = photo::noiseSigma(rig.iso()) * .6f;
        pp.seed = float(frameIndex_ % 64);
    }
    renderer.postProcess(cam, main_, pp, 0, fb.x, fb.y);
}

// Simulation only: the same input, player and wildlife updates as a full Field frame, with nothing drawn.
void Game::stepFieldOnly(float dt) {
    dt = std::min(dt, .1f);
    platform_->beginFrame(input_, injected);
    globalKeys(input_);
    if (!controlsOpen) {
        updateField(input_, dt);
        // Poses feed the head look-at and the ray tests, so they advance exactly as in a drawn frame.
        wild.buildFrame(accumulator_, pos_ + vec3(0, eyeHeight_, 0), 1.f);
        updateAudio(dt, input_);   // the calls and the mute are part of the simulation a scripted run checks, drawn or not
    }
    captureFlash = std::max(0.f, captureFlash - dt * 8.f);
    if (hintTimer > 0) hintTimer -= dt;
    if (audio_.offline()) audio_.pump(dt);
}

// Keys that work on every screen: K mutes or unmutes, H or F1 shows or hides the controls panel, and Esc closes that panel before it does anything else.
void Game::globalKeys(Input& in) {
    if (in.pressed[int(Action::ToggleMute)]) toggleMute();
    if (in.pressed[int(Action::ShowControls)]) setControlsOpen(!controlsOpen);
    else if (controlsOpen && in.pressed[int(Action::Pause)]) { setControlsOpen(false); in.pressed[int(Action::Pause)] = false; }
}

void Game::frame(float dt, bool render) {
    if (!render && screen == Screen::Field && !capture_.active()) { stepFieldOnly(dt); return; }
    {
        static const char* off = std::getenv("WL_OPT_OFF");
        static const bool serial = off && std::strstr(off, "overlap");   // old behaviour: wait for the previous frame itself
        // Slot frameFenceIdx_ holds the fence of the frame before the previous one (the previous frame's fence is in the other slot).
        for (GLsync& f : frameFence_) {
            if (!f) continue;
            if (!serial && &f != &frameFence_[frameFenceIdx_]) continue;
            glClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000);
            glDeleteSync(f);
            f = nullptr;
        }
    }
    auto cpuStart = std::chrono::steady_clock::now();
    const float rawDt = dt;   // the real frame time: the simulation's step is clamped below, the frame counter must not be
    dt = std::min(dt, .1f);
    platform_->beginFrame(input_, injected);
    glm::ivec2 size = platform_->framebufferSize();
    if (size.x > 0 && size.y > 0 && size != fb) {
        fb = size;
        resizeTargets();
        logInfo("Resized to %dx%d (internal %dx%d)", fb.x, fb.y, main_.w, main_.h);
    }
    if (quality != appliedQuality_ || extraLow != appliedExtraLow_) applyQuality();
    Input& in = input_;
    if (in.pressed[int(Action::ToggleDebug)]) debugOverlay = !debugOverlay;
    globalKeys(in);
    if (screen != Screen::Field) mapOpen = false;   // the map belongs to the field view

    switch (screen) {
        case Screen::Menu:
            world.env.update(dt);
            renderField(dt);
            break;
        case Screen::Field:
            if (capture_.active()) { updateCapture(in, dt); break; }   // a photograph is rendering: the world holds still
            if (controlsOpen) { renderField(0.f); break; }             // reading the controls: the world holds still, as in the pause screen
            updateField(in, dt);
            renderField(dt);
            if (captureStartPending_) { freezeFramebuffer(); captureStartPending_ = false; }
            updateAudio(dt, in);
            break;
        case Screen::Pause:
        case Screen::Journal:
        case Screen::Review:
        case Screen::Summary:
            // The world holds still while reading; the last image remains behind the panels.
            renderField(0.f);
            if (in.pressed[int(Action::Pause)] || (screen == Screen::Review && in.pressed[int(Action::OpenReview)]) || (screen == Screen::Journal && in.pressed[int(Action::OpenJournal)])) {
                if (screen != Screen::Summary) {
                    screen = Screen::Field;
                    platform_->setMouseCaptured(true);
                }
            }
            break;
    }
    captureFlash = std::max(0.f, captureFlash - dt * 8.f);
    if (hintTimer > 0) hintTimer -= dt;
    if (audio_.offline()) audio_.pump(dt);   // a scripted run has no playback device: advance the mixer by the frame's time instead

    drawUi();
    frameFence_[frameFenceIdx_] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    frameFenceIdx_ ^= 1;
    auto cpuEnd = std::chrono::steady_clock::now();
    cpuMs = glm::mix(cpuMs, std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count(), .1f);
    gpuMs = renderer.timers.frameGpuMs();
    // Frames per second come from the real frame time. The simulation step is clamped to 0.1 s (so a hitch cannot launch the
    // player), which used to make this counter read 10 fps for a game running at 5.
    if (rawDt > 0) fps = glm::mix(fps, 1.f / rawDt, .05f);
    if (perfMode) {
        auto& t = renderer.timers;
        perfSamples.push_back({std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count(), t.frameGpuMs(), rawDt * 1000.f, {t.shadow.ms(), t.reflection.ms(), t.prepass.ms(), t.ssao.ms(), t.opaque.ms(), t.water.ms(), t.post.ms()}});
    }
}

void Game::drawUi() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (scriptedMouse.active) {   // after the backend, so the physical cursor cannot override it
        ImGuiIO& sio = ImGui::GetIO();
        sio.AddMousePosEvent(scriptedMouse.pos.x, scriptedMouse.pos.y);
        sio.AddMouseButtonEvent(0, scriptedMouse.down);
    }
    ImGui::NewFrame();
    if (!hideHud) {
        switch (screen) {
            case Screen::Menu: drawMenu(*this); break;
            case Screen::Field: drawHud(*this); break;
            case Screen::Review: drawReview(*this); break;
            case Screen::Journal: drawJournal(*this); break;
            case Screen::Pause: drawPause(*this); break;
            case Screen::Summary: drawSummary(*this); break;
        }
        drawSoundAndHelpButtons(*this);   // the speaker and "?" in the top right, on every screen
        if (controlsOpen) drawControlsPanel(*this);
    }
    ImGui::Render();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fb.x, fb.y);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool Game::animalVisible(const wildlife::Animal& a) {
    vec3 eye = pos_ + vec3(0, eyeHeight_, 0);
    vec3 target = a.poseValid ? a.headPos : vec3(a.pos.x, a.y + 1.f, a.pos.y);
    vec3 d = target - eye;
    float dist = glm::length(d);
    if (dist < .01f) return true;
    d /= dist;
    vec3 f(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    float cosF = glm::dot(d, f);
    if (cosF <= 0.f) return false;
    vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0))), u = glm::cross(r, f);
    float fov = rig.raised ? rig.fovY() : glm::radians(60.f);
    float ty = std::tan(fov * .5f), tx = ty * float(fb.x) / float(std::max(fb.y, 1));
    if (std::abs(glm::dot(d, u) / cosF) > ty || std::abs(glm::dot(d, r) / cosF) > tx) return false;
    // Terrain between the eye and the animal.
    int n = std::clamp(int(dist / 2.f), 4, 160);
    for (int i = 1; i < n; i++) {
        vec3 q = glm::mix(eye, target, float(i) / float(n));
        if (world.groundHeight(vec2(q.x, q.z)) > q.y) return false;
    }
    return true;
}

void Game::writeSimState(std::FILE* f, int step, const char* tag) {
    if (!f) return;
    int outside = 0, floating = 0, overlapping = 0;
    for (auto& a : wild.animals()) {
        outside += world::Reserve::contains(a.pos) ? 0 : 1;
        if (a.flightH > .05f) continue;   // birds in the air are meant to be off the ground
        bool duck = a.sp->family == wildlife::Family::Duck;
        float ground = duck ? std::max(world.groundHeight(a.pos), world::kWaterLevel) : world.groundHeight(a.pos);
        if (std::abs(a.y - ground) > .35f) floating++;                                         // off the terrain, or sunk into it
        if (!duck && world.blocked(a.pos, a.sp->bodyRadius * .5f)) overlapping++;              // inside a tree, rock or stump
    }
    std::fprintf(f, "STEP %d t=%.4f tag=%s player=(%.4f,%.4f,%.4f) yaw=%.4f pitch=%.4f speed=%.4f hash=%llu playerInReserve=%d animalsOutsideReserve=%d animalsOffGround=%d animalsInObstacles=%d\n", step, simTime_,
                 tag, pos_.x, pos_.y, pos_.z, yaw, pitch, speed_, (unsigned long long)wild.stateHash(), int(world::Reserve::contains(vec2(pos_.x, pos_.z))), outside, floating, overlapping);
    for (auto& a : wild.animals()) {
        float dist = glm::distance(vec2(pos_.x, pos_.z), a.pos);
        std::fprintf(f, "  A%02d %-12s %-22s pos=(%.4f,%.4f) y=%.4f speed=%.4f dist=%.4f level=%.4f aw=%d brain=%s vis=%d\n", a.id, a.sp->id.c_str(), wildlife::behaviourLabel(a.behaviour), a.pos.x, a.pos.y, a.y,
                     a.speed, dist, a.dist.level, int(a.dist.awareness), wildlife::brainModeLabel(a.brain.mode), int(animalVisible(a)));
    }
    std::fflush(f);
}

void Game::logAnimalDiag(const char* tag) {
    logInfo("DIAG[%s] simT=%.2f cam=(%.1f,%.1f,%.1f) yaw=%.1f pitch=%.1f animalsDrawn=%d submitted=%zu terrainPrepassSamples=%u (control)", tag, simTime_, camPos_.x, camPos_.y, camPos_.z,
            glm::degrees(yaw), glm::degrees(pitch), renderer.stats.animalsDrawn, wild.draws().size(), renderer.diagTerrainSamples);
    auto& all = wild.animals();
    for (auto& d : wild.draws()) {
        float dist = glm::distance(d.center, camPos_);
        if (dist > 80.f) continue;
        glm::vec4 c = prevVP_ * glm::vec4(d.center, 1.f);   // last rendered frame, no jitter
        float nx = c.w > 1e-4f ? c.x / c.w : -99.f, ny = c.w > 1e-4f ? c.y / c.w : -99.f;
        const char* sp = "?";
        const char* st = "?";
        if (d.id >= 1 && d.id <= int(all.size())) { sp = all[d.id - 1].sp->id.c_str(); st = wildlife::behaviourLabel(all[d.id - 1].behaviour); }
        const render::Renderer::AnimalPassDiag* pd = nullptr;
        for (auto& e : renderer.animalDiag) if (e.id == d.id) pd = &e;
        // CPU-side sanity of the data the vertex shader skins with.
        if (d.id >= 1 && d.id <= int(all.size()) && dist < 10.f) {
            const auto& pal = wild.palette();
            const int nj = int(all[d.id - 1].sp->rig.model->joints.size());
            int bad = 0;
            float maxAbs = 0.f;
            for (int j = 0; j < nj; j++) {
                const glm::mat4& m = pal[size_t(d.jointOffset + j)];
                for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { float v = m[c][r]; if (!std::isfinite(v)) bad++; else maxAbs = std::max(maxAbs, std::abs(v)); }
            }
            bool worldBad = false;
            for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) if (!std::isfinite(d.world[c][r])) worldBad = true;
            // The joint buffer as the GPU holds it, against the palette the CPU wrote.
            std::vector<glm::mat4> gpuPal;
            gpuPal.resize(size_t(nj));
            renderer.diagReadJoints(d.jointOffset, nj, gpuPal.data());
            float maxDiff = 0.f;
            for (int j = 0; j < nj; j++)
                for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) maxDiff = std::max(maxDiff, std::abs(gpuPal[size_t(j)][c][r] - pal[size_t(d.jointOffset + j)][c][r]));
            // The vertex shader's maths, repeated on the CPU for vertices read back from the GPU's own buffers.
            int tested = 0, inView = 0, behindCam = 0, nonFinite = 0;
            float minW = 1e9f, maxW = -1e9f;
            const auto& sm = d.model->lods[0].subs[0];
            std::vector<uint32_t> idxs(std::min<uint32_t>(sm.indexCount, 3000u));
            glGetNamedBufferSubData(d.model->ebo.id, GLintptr(sm.firstIndex) * 4, GLsizeiptr(idxs.size() * 4), idxs.data());
            for (uint32_t vi : idxs) {
                fmt::Vertex v;
                glGetNamedBufferSubData(d.model->vbo.id, GLintptr(vi) * GLintptr(sizeof v), GLsizeiptr(sizeof v), &v);
                float ws = 0.f;
                glm::mat4 skin(0.f);
                for (int k = 0; k < 4; k++) { float w = v.weights[k] / 255.f; ws += w; skin += w * pal[size_t(d.jointOffset + v.joints[k])]; }
                skin /= ws;
                glm::vec4 P = d.world * skin * glm::vec4(v.pos[0], v.pos[1], v.pos[2], 1.f);
                glm::vec4 clip = prevVP_ * P;
                tested++;
                if (!std::isfinite(clip.x) || !std::isfinite(clip.y) || !std::isfinite(clip.w)) { nonFinite++; continue; }
                minW = std::min(minW, clip.w); maxW = std::max(maxW, clip.w);
                if (clip.w <= 0.f) { behindCam++; continue; }
                if (std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w) inView++;
            }
            logInfo("   CPU-REPLAY id=%d: gpuPaletteMaxDiff=%.6f | %d vertices read back from the GPU vertex/index buffers: inView=%d behindCamera=%d nonFinite=%d clipW range [%.2f..%.2f]", d.id, maxDiff, tested, inView, behindCam, nonFinite, minW, maxW);
            const glm::mat4& m0 = pal[size_t(d.jointOffset)];
            logInfo("   DATA id=%d jointOffset=%d joints=%d paletteSize=%zu nonFinite=%d maxAbs=%.2f worldNonFinite=%d model.t=(%.1f,%.1f,%.1f) joint0.t=(%.2f,%.2f,%.2f) joint0.diag=(%.2f,%.2f,%.2f)", d.id, d.jointOffset, nj, pal.size(), bad, maxAbs,
                    int(worldBad), d.world[3][0], d.world[3][1], d.world[3][2], m0[3][0], m0[3][1], m0[3][2], m0[0][0], m0[1][1], m0[2][2]);
        }
        logInfo("   id=%2d %-12s %-10s dist=%6.1fm lod=%d idx=%d radius=%.2f ndc=(%5.2f,%5.2f) clipW=%.2f inFrustum=%d samples: prepass=%u colour=%u | noCull=%u noDepth=%u raw=%u vertexOnly=%u", d.id, sp, st, dist, d.lod,
                pd ? pd->indexCount : 0, d.radius, nx, ny, c.w, pd ? int(pd->inFrustum) : -1, pd ? pd->prepassSamples : 0u, pd ? pd->colorSamples : 0u, pd ? pd->noCullSamples : 0u,
                pd ? pd->noDepthSamples : 0u, pd ? pd->rawSamples : 0u, pd ? pd->vertexOnlySamples : 0u);
    }
}

bool Game::screenshot(const std::string& path) {
    std::vector<uint8_t> px(size_t(fb.x) * fb.y * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fb.x, fb.y, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    std::vector<uint8_t> flip(px.size());
    size_t row = size_t(fb.x) * 3;
    for (int y = 0; y < fb.y; y++) memcpy(&flip[size_t(y) * row], &px[size_t(fb.y - 1 - y) * row], row);
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    return stbi_write_png(path.c_str(), fb.x, fb.y, 3, flip.data(), int(row)) != 0;
}

}  // namespace wl::game
