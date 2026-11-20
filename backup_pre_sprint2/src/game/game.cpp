#include "game/game.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.hpp"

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
#ifndef NDEBUG
    gl::enableDebugOutput();
#endif
    auto t0 = std::chrono::steady_clock::now();
    assets_ = new assets::AssetCache(dataRoot);

    std::vector<assets::ManifestEntry> manifest;
    std::string err;
    if (!assets::loadManifest(dataRoot + "/assets/manifest.csv", manifest, err)) logError("Asset manifest: %s", err.c_str());
    else logInfo("Asset manifest: %zu entries", manifest.size());

    if (!world.init(dataRoot + "/cache", dataRoot + "/assets/realworld", seed)) { assetError = "Terrain data missing: see the log."; return false; }
    if (!renderer.init(*assets_, world)) { assetError = "Shader error: " + renderer.lastError; logError("%s", assetError.c_str()); return false; }
    if (!wild.init(*assets_, world, seed)) { assetError = "Animal assets missing. Run wl_cook. See log."; logError("%s", assetError.c_str()); return false; }
    if (!capture_.init(renderer)) { assetError = "Capture shader failed."; return false; }
    if (!assets_->errors.empty()) { assetError = assets_->errors.front(); }
    audio_.init();
    main_.create(width, height);
    fb = {width, height};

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

    // Menu backdrop: a view along the glen.
    vec2 s = world::startPoint();
    pos_ = vec3(s.x, world.groundHeight(s), s.y);
    lookAtPoint(vec3(world::lochCenter().x, 10.f, world::lochCenter().y));
    logInfo("Startup: %.2f s, VRAM estimate %.0f MB", std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count(), renderer.vramEstimate() / 1e6f);
    (void)autoMode;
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
        {"A red deer stag on the open moor", "RedDeerStag", "Stags keep near the hinds at this time of year. Check the open ground west of the meadow.", 3},
        {"A hind with the herd", "RedDeerHind", "Hinds are the wariest deer. Approach downwind and crouch inside 100 m.", 3},
        {"A calf staying close to its mother", "RedDeerCalf", "Calves stay close to a hind. A long lens lets you keep your distance.", 3},
        {"A grey heron fishing", "Heron", "Watch the eastern shallows. Patience gets you a strike.", 2},
        {"A red fox working the woodland edge", "Fox", "Foxes keep moving along the pines. Listen, then wait ahead of it.", 2},
        {"A mountain hare", "MountainHare", "Hares sit tight on the hummocks until you are close.", 2},
    };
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
    hint("Right-click raises the camera. The red deer herd is somewhere between you and the loch.", 9.f);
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
    float maxSpeed = crouched ? .85f : rig.raised ? 1.05f : in.down[int(Action::Sprint)] ? 4.4f : 1.75f;
    vec2 target = wish * maxSpeed;
    vel_ += (target - vel_) * std::min(1.f, dt * 8.f);
    vec2 p(pos_.x, pos_.z);
    vec2 next = p + vel_ * dt;
    // Keep out of deep water and off near-vertical ground.
    float h = world.groundHeight(next);
    if (h < -.7f || world.terrain.slopeAt(next.x, next.y) > .55f) next = p;
    next = world.pushOut(next, .35f);
    next = glm::clamp(next, vec2(-world::kWorldSize * .48f), vec2(world::kWorldSize * .48f));
    speed_ = glm::length(next - p) / std::max(dt, 1e-4f);
    pos_.x = next.x; pos_.z = next.y;
    float gy = world.groundHeight(next);
    pos_.y += (gy - pos_.y) * std::min(1.f, dt * 12.f);
    float eyeT = crouched ? .95f : 1.68f;
    eyeHeight_ += (eyeT - eyeHeight_) * std::min(1.f, dt * 7.f);
    // Footsteps and soft head-bob: disabled while looking through the camera.
    stepDist_ += speed_ * dt;
    float stride = crouched ? .55f : 1.2f;
    if (stepDist_ > stride) {
        stepDist_ = 0;
        float g = std::min(1.f, speed_ / 3.f) * .35f + .08f;
        audio_.play(audio::Oneshot::Footstep, crouched ? g * .35f : g);
    }
    bob_ += speed_ * dt * 5.2f;
}

void Game::takePhoto() {
    audio_.play(audio::Oneshot::Shutter, .8f);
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
    auto ph = capture_.capture(renderer, wild, world.env, rig, ci, photoDir, ++photoCounter_);
    updateObjectives(ph);
    photos.push_back(std::move(ph));
    // Evict old GPU copies, files stay on disk.
    if (photos.size() > 40) photos[photos.size() - 41].texture.reset();
    reviewIndex = int(photos.size()) - 1;
    captureFlash = 1.f;
    main_.historyValid = false;
    const auto& last = photos.back();
    hint(last.subjectName.empty() ? std::string("Frame ") + std::to_string(last.number) + " saved." : std::string("Frame ") + std::to_string(last.number) + ": " + last.subjectName + ", " + std::to_string(last.eval.stars) + " stars. Press Tab to review.", 3.5f);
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
    // Occasional calls, tied to an actual animal so that direction information is genuine.
    callTimer_ -= dt;
    if (callTimer_ <= 0) {
        callTimer_ = ambientRng_.range(14.f, 40.f);
        auto& list = wild.animals();
        Animal& a = list[ambientRng_.next() % list.size()];
        vec3 p(a.pos.x, a.y, a.pos.y);
        float d = glm::distance(p, pos_);
        if (d < 500.f) {
            vec3 to = glm::normalize(p - pos_);
            float side = glm::dot(to, vec3(-std::cos(yaw), 0, std::sin(yaw)));
            float gain = std::clamp(70.f / (d + 30.f), 0.f, .9f);
            using O = audio::Oneshot;
            switch (a.sp->family) {
                case wildlife::Family::Deer: if (a.sp->id == "RedDeerStag") audio_.play(O::CallStag, gain, side); break;
                case wildlife::Family::Duck: audio_.play(O::CallDuck, gain, side); break;
                case wildlife::Family::Wader: audio_.play(O::CallHeron, gain, side); break;
                case wildlife::Family::Fox: audio_.play(O::CallFox, gain * .7f, side); break;
                default: audio_.play(O::CallCurlew, gain * .5f, side); break;
            }
        } else {
            audio_.play(audio::Oneshot::CallCurlew, .12f, ambientRng_.range(-.8f, .8f));
        }
    }
}

void Game::updateField(const Input& in, float dt) {
    updatePlayer(in, dt);
    // Fixed-step simulation keeps behaviour deterministic and frame-rate independent.
    world.env.update(dt);
    if (world.env.hour > 21.f && preset == 0) world.env.hour = 21.f;
    const float step = 1.f / 30.f;
    accumulator_ += dt;
    wildlife::PlayerInfo pi;
    pi.pos = pos_ + vec3(0, eyeHeight_, 0);
    pi.speed = freezeWildlifePerception ? 0.f : speed_;
    pi.crouched = crouched;
    if (freezeWildlifePerception) pi.pos = vec3(1e6f);
    int guard = 0;
    while (accumulator_ >= step && guard++ < 8) {
        wild.fixedUpdate(pi, step);
        simTime_ += step;
        accumulator_ -= step;
    }
    // Camera ray from the selected AF point.
    vec2 uv = rig.afPointUv();
    float fov = rig.fovY();
    float aspectVF = 1.5f;
    vec3 f(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0))), u = glm::cross(r, f);
    float ty = std::tan(fov * .5f), tx = ty * aspectVF;
    vec3 rayDir = glm::normalize(f + r * (uv.x * 2.f - 1.f) * tx + u * (uv.y * 2.f - 1.f) * ty);
    float fbAspect = float(fb.x) / fb.y;
    // Probe the rendered depth at the matching on-screen position (view is 3:2 masked inside the window).
    vec2 probe((uv.x - .5f) * aspectVF / fbAspect + .5f, uv.y);
    if (rig.raised) renderer.requestDepthProbe(main_, probe, .12f);
    photo::FocusState prev = rig.focus;
    rig.update(in, dt, autoEv, renderer.probedDistance(), camPos_, rayDir, wild, crouched);
    if (rig.focus == photo::FocusState::Locked && prev != photo::FocusState::Locked) audio_.play(audio::Oneshot::AfBeep, .45f);
    if (rig.shutterReleaseEvent) takePhoto();
    if (in.pressed[int(Action::OpenReview)]) {
        if (!photos.empty()) { screen = Screen::Review; platform_->setMouseCaptured(false); }
        else hint("No frames yet. Raise the camera with right-click, then click to shoot.");
    }
    if (in.pressed[int(Action::OpenJournal)]) { screen = Screen::Journal; platform_->setMouseCaptured(false); }
    if (in.pressed[int(Action::Pause)]) { screen = Screen::Pause; platform_->setMouseCaptured(false); }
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
    float bobAmp = rig.raised ? 0.f : .012f;
    camPos_ = pos_ + vec3(0, eyeHeight_ + std::sin(bob_) * bobAmp * std::min(1.f, speed_), 0);
    vec2 sw = t > .5f ? rig.swayAt(simTime_, crouched) : vec2(0);
    float y2 = yaw + sw.x, p2 = pitch + sw.y;
    vec3 f(std::sin(y2) * std::cos(p2), std::sin(p2), std::cos(y2) * std::cos(p2));
    view_ = glm::lookAtRH(camPos_, camPos_ + f, vec3(0, 1, 0));

    mat4 proj = render::reversedInfinitePerspective(fovY, aspect, nearZ);
    mat4 jittered = proj;
    frameIndex_++;
    vec2 jit(haltonSeq((frameIndex_ % 16) + 1, 2) - .5f, haltonSeq((frameIndex_ % 16) + 1, 3) - .5f);
    jittered[2][0] += jit.x * 2.f / fb.x;
    jittered[2][1] += jit.y * 2.f / fb.y;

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
        pp.focusM = rig.focusM;
        pp.cocScale = focal * focal / (n * std::max(s1 - focal, 1.f)) * s1 * 1e-3f / photo::kSensorH * float(fb.y);
        pp.maxCocPx = 42.f;
        pp.wbGains = photo::whiteBalanceGains(rig.s.wbKelvin);
        pp.clipWarn = rig.s.clipWarn;
        pp.noiseSigma = photo::noiseSigma(rig.iso()) * .6f;
        pp.seed = float(frameIndex_ % 64);
    }
    renderer.postProcess(cam, main_, pp, 0, fb.x, fb.y);
}

void Game::frame(float dt) {
    if (frameFence_) {
        glClientWaitSync(frameFence_, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000);
        glDeleteSync(frameFence_);
        frameFence_ = nullptr;
    }
    auto cpuStart = std::chrono::steady_clock::now();
    dt = std::min(dt, .1f);
    platform_->beginFrame(input_, injected);
    glm::ivec2 size = platform_->framebufferSize();
    if (size.x > 0 && size.y > 0 && size != fb) {
        fb = size;
        main_.create(fb.x, fb.y);
        logInfo("Resized to %dx%d", fb.x, fb.y);
    }
    Input& in = input_;
    if (in.pressed[int(Action::ToggleDebug)]) debugOverlay = !debugOverlay;

    switch (screen) {
        case Screen::Menu:
            world.env.update(dt);
            renderField(dt);
            break;
        case Screen::Field:
            updateField(in, dt);
            renderField(dt);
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

    drawUi();
    frameFence_ = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    auto cpuEnd = std::chrono::steady_clock::now();
    cpuMs = glm::mix(cpuMs, std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count(), .1f);
    gpuMs = renderer.timers.frameGpuMs();
    if (dt > 0) fps = glm::mix(fps, 1.f / dt, .05f);
    if (perfMode) perfSamples.push_back({std::chrono::duration<float, std::milli>(cpuEnd - cpuStart).count(), renderer.timers.frameGpuMs(), dt * 1000.f});
}

void Game::drawUi() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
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
    }
    ImGui::Render();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fb.x, fb.y);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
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
