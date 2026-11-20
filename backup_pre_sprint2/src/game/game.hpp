// Expedition flow: menu → field (explore, observe, shoot) → review → summary. Owns the main loop's per-frame work.
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "assets/assets.hpp"
#include "assets/manifest.hpp"
#include "audio/audio.hpp"
#include "core/platform.hpp"
#include "photo/camera_rig.hpp"
#include "photo/capture.hpp"
#include "render/renderer.hpp"
#include "wildlife/wildlife.hpp"
#include "world/world.hpp"

namespace wl::game {

enum class Screen { Menu, Field, Review, Journal, Pause, Summary };

struct Objective {
    std::string title, speciesId, hint;
    int minStars = 3;
    bool done = false;
    int bestScore = 0;
};

struct PerfSample { float cpuMs, gpuMs, frameMs; };

class Game {
public:
    bool init(Platform& platform, const std::string& dataRoot, uint64_t seed, int width, int height, bool autoMode);
    void frame(float dt);
    void shutdown();

    // Scriptable pose access for repeatable evidence shots and the test driver.
    void setPose(glm::vec3 pos, float yaw, float pitch);
    void lookAtPoint(glm::vec3 target);
    void startExpedition(int preset);
    void teleportNear(wildlife::Animal& a, float distance, float angleOffsetDeg, float eyeHeight);
    bool screenshot(const std::string& path);

    // Input injection for the driver.
    std::vector<Action> injected;
    Screen screen = Screen::Menu;
    world::World world;
    wildlife::Wildlife wild;
    photo::CameraRig rig;
    render::Renderer renderer;
    std::vector<photo::Photo> photos;
    int reviewIndex = 0;
    bool debugOverlay = false;
    bool freezeWildlifePerception = false;
    bool hideHud = false;
    bool debugNoTaa = false;
    int quality = 2;
    std::string photoDir;
    std::string lastScreenshotPath;
    bool wantExit = false;
    bool perfMode = false;
    std::vector<PerfSample> perfSamples;
    glm::vec3 playerPos() const { return pos_; }

    // HUD draws from these.
    float fps = 0, cpuMs = 0, gpuMs = 0;
    float autoEv = 12.f, displayedEv = 12.f;
    glm::ivec2 fb{1280, 720};
    bool crouched = false;
    float yaw = 0, pitch = 0;
    int preset = 0;
    std::vector<Objective> objectives;
    std::vector<bool> lensKit{true, true, true};
    std::map<std::string, bool> sighted;
    std::map<std::string, int> speciesBest;
    double expeditionStart = 0;
    float hintTimer = 0;
    std::string hintText;
    float captureFlash = 0.f;
    std::string assetError;

private:
    void updateField(const Input& in, float dt);
    void updatePlayer(const Input& in, float dt);
    void renderField(float dt);
    void takePhoto();
    void updateObjectives(const photo::Photo& p);
    void buildObjectives();
    void hint(const std::string& text, float seconds = 5.f);
    void drawUi();
    void updateAudio(float dt, const Input& in);

    Platform* platform_ = nullptr;
    assets::AssetCache* assets_ = nullptr;
    photo::PhotoCapture capture_;
    render::Targets main_;
    audio::Audio audio_;
    Input input_;
    glm::vec3 pos_{0};
    float eyeHeight_ = 1.68f, speed_ = 0;
    glm::vec2 vel_{0};
    float bob_ = 0, stepDist_ = 0;
    double simTime_ = 0;
    float accumulator_ = 0;
    int frameIndex_ = 0;
    glm::mat4 prevVP_{1.f};
    glm::vec3 camPos_{0};
    glm::mat4 view_{1.f};
    float callTimer_ = 10.f;
    Pcg32 ambientRng_{9};
    bool afBeeped_ = false;
    bool pendingCapture_ = false;
    int photoCounter_ = 0;
    GLsync frameFence_ = nullptr;   // keeps the CPU within one frame of the GPU: even cadence, low latency
    friend void drawHud(Game& g);
    friend void drawMenu(Game& g);
    friend void drawReview(Game& g);
    friend void drawJournal(Game& g);
    friend void drawSummary(Game& g);
    friend void drawPause(Game& g);
};

void applyUiStyle();
void drawHud(Game& g);
void drawMenu(Game& g);
void drawReview(Game& g);
void drawJournal(Game& g);
void drawSummary(Game& g);
void drawPause(Game& g);

// Species notes shown in the journal; simplified summaries of the sources listed in-game.
struct FieldNote { const char* speciesId; const char* habitat; const char* behaviour; const char* source; };
const std::vector<FieldNote>& fieldNotes();

}  // namespace wl::game
