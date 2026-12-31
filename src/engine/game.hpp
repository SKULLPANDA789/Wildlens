// Expedition flow: menu → field (explore, observe, shoot) → review → summary. Owns the main loop's per-frame work.
#pragma once
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "engine/assets/assets.hpp"
#include "engine/assets/manifest.hpp"
#include "audio/audio.hpp"
#include "core/platform.hpp"
#include "player/navigation/nearby.hpp"
#include "camera/rig/camera_rig.hpp"
#include "camera/photography/capture.hpp"
#include "rendering/renderer/renderer.hpp"
#include "wildlife/shared/wildlife.hpp"
#include "player/navigation/mapview.hpp"
#include "environment/world.hpp"

struct ImDrawList;   // Dear ImGui, global namespace

namespace wl::game {

enum class Screen { Menu, Field, Review, Journal, Pause, Summary };

struct Objective {
    std::string title, speciesId, hint;
    int minStars = 3;
    bool done = false;
    int bestScore = 0;
};

struct PerfSample { float cpuMs, gpuMs, frameMs; float pass[7]; };   // pass: shadow, reflection, prepass, ssao, opaque, water, post (GPU ms)

class Game {
public:
    bool init(Platform& platform, const std::string& dataRoot, uint64_t seed, int width, int height, bool autoMode);
    // One frame. With render = false (scripted runs only, in the Field screen) it runs exactly the same input, player and
    // wildlife simulation but draws nothing and touches no GPU state, so a long scenario costs seconds, not minutes.
    void frame(float dt, bool render = true);
    void shutdown();

    // Scripted runs: appends one record per step to `f` (simulation time, player pose, and for every animal its state,
    // position, speed, distance from the player, disturbance level and whether the player can see it). The record
    // contains nothing wall-clock dependent, so identical runs produce identical files.
    void writeSimState(std::FILE* f, int step, const char* tag);
    bool animalVisible(const wildlife::Animal& a);   // inside the camera's view and not hidden by terrain

    // Scriptable pose access for repeatable evidence shots and the test driver.
    void setPose(glm::vec3 pos, float yaw, float pitch);
    void lookAtPoint(glm::vec3 target);
    void startExpedition(int preset);
    void teleportNear(wildlife::Animal& a, float distance, float angleOffsetDeg, float eyeHeight);
    bool screenshot(const std::string& path);
    // Scripted diagnosis: logs, for every animal within 80 m of the camera, where it is, whether it was submitted and
    // frustum-visible, and how many samples passed the depth prepass and the colour pass (needs renderer.diagAnimals).
    void logAnimalDiag(const char* tag);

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
    int quality = 2;                 // 0 Low (integrated GPUs), 1 Medium, 2 High. Changing it re-applies the preset (applyQuality).
    bool extraLow = false;           // Sprint 3 "Extra Low": the Low preset at half internal resolution with shorter LODs and thinner grass (only with quality 0)
    int presetIndex() const { return quality == 0 && extraLow ? 0 : quality + 1; }   // menu order: Extra Low, Low, Medium, High
    void setPresetIndex(int i) { quality = std::max(0, i - 1); extraLow = i == 0; }
    float renderScale = 1.f;         // internal resolution as a fraction of the window: Low renders 2/3 and upsamples to the window
    float renderScaleOverride = 0.f; // --render-scale: forces a scale whatever the preset says (measurement)
    int shadowCascades = 4;          // cascades drawn per frame (Low draws 2)
    std::string photoDir;
    // --- photographs (Sprint 3): the capture is a job advanced a little each frame ---
    int captureResolution = 0;       // index into photo::captureResolutions(); R cycles it, the menu and pause screens list it
    float captureBudgetMs = 60.f;    // real time one frame spends advancing a photograph (scripted runs raise it to finish sooner)
    bool captureBusy() const { return capture_.active(); }
    float captureProgress() const { return capture_.progress(); }
    std::string captureStatus() const { return capture_.statusText(); }
    float captureElapsedS() const { return float(captureClock_); }
    photo::PhotoCapture& captureEngine() { return capture_; }
    photo::CaptureInput makeCaptureInput(int resolution, int forceTile = 0);
    void cancelCapture();
    gl::Texture freezeTex;           // the frame as it was when the shutter fired, shown behind the progress panel
    bool freezeReady = false;
    std::string lastScreenshotPath;
    bool wantExit = false;
    bool perfMode = false;
    std::vector<PerfSample> perfSamples;
    glm::vec3 playerPos() const { return pos_; }
    glm::vec2 playerXZ() const { return {pos_.x, pos_.z}; }
    double simSeconds() const { return simTime_; }   // fixed-step simulation clock

    // --- navigation (Sprint 2, S2-04) ---
    // The tracked animal's live position, refreshed every frame from the simulation; the minimap, the full map and the compass
    // all draw from this one record, so they cannot disagree with each other or with the animal.
    struct NavMarker {
        bool valid = false;
        int animalId = 0;
        std::string speciesId, speciesName;
        glm::vec2 world{0};          // the animal's position now (x, z)
        float distanceM = 0;         // horizontal distance from the player
        float bearingDeg = 0;        // compass bearing, clockwise from north
        float relativeDeg = 0;       // from where the player faces, + = right
    };
    NavMarker nav;
    // Scripted (--auto) runs only: a mouse position and button state fed straight into Dear ImGui after the platform backend has
    // polled, so a script can click on map markers through the real hit-testing without touching the operating system's cursor.
    struct ScriptedMouse { bool active = false; glm::vec2 pos{0}; bool down = false; };
    ScriptedMouse scriptedMouse;
    int trackedId = 0;               // animal being tracked, 0 = none
    int trackedObjective = -1;       // the objective it was picked from, or -1
    bool mapOpen = false;            // the full map (M)
    bool minimapNorthUp = false;     // N: north-up instead of heading-up
    gl::Texture mapTex;              // the reserve, baked from the real height field and cover masks (RGBA8)
    void toggleMap();
    void trackObjective(int index);  // nearest animal of that objective's species
    bool trackAnimal(int id);        // false (and nothing tracked) if there is no such animal
    void clearTracking();
    void cycleTracking();            // T: next unfinished objective, then off
    void updateTracking();           // called every frame; handles an animal that is no longer available
    void trackNearest();             // G: the nearest animal (of the nearest species), then the next species, wrapping round
    std::vector<AnimalPoint> animalPoints();         // every animal as a (species, position) record for the nearby-wildlife logic (game/nearby.hpp)
    // The list drawn under the minimap: wildlife within kNearbyRangeM, nearest group first. Refreshed a few times a second, not every frame.
    const std::vector<NearbyEntry>& nearbyList() const { return nearby_; }
    static constexpr float kNearbyRangeM = 400.f;

    // --- sound and help (safari sprint) ---
    bool controlsOpen = false;       // the Controls / Help panel (H or F1, the "?" button, the pause and start menus)
    bool controlsJustOpened = false; // the panel was opened this frame: it starts at the top
    float controlsScroll = -1.f;     // scripted runs set this to show a lower part of the panel; < 0 leaves the scrolling to the player
    void setControlsOpen(bool open);
    void toggleMute();               // K and the speaker button: silences or restores every sound
    bool soundMuted() const { return audio_.muted(); }
    audio::Audio& audioEngine() { return audio_; }
    const audio::Audio& audioEngine() const { return audio_; }
    // Calls the wildlife has made so far (for the verification scenarios): how many played, and the last one's details.
    struct CallLog { int played = 0, alerts = 0, alarms = 0; std::string lastSpecies, lastClip; float lastDistance = 0.f; std::map<std::string, int> bySpecies; };
    CallLog callLog;

    // HUD draws from these.
    float fps = 0, cpuMs = 0, gpuMs = 0;
    float autoEv = 12.f, displayedEv = 12.f;
    glm::ivec2 fb{1280, 720};
    bool crouched = false;
    bool sprinting = false;          // Shift held while moving, not crouched, camera lowered
    float playerSpeed() const { return speed_; }   // m/s over the ground, measured from the distance actually covered this frame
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
    void updateCapture(const Input& in, float dt);
    void finishCapture();
    void freezeFramebuffer();
    bool captureStartPending_ = false;
    double captureClock_ = 0;
    void updateObjectives(const photo::Photo& p);
    void buildObjectives();
    void hint(const std::string& text, float seconds = 5.f);
    void drawUi();
    void updateAudio(float dt, const Input& in);
    void globalKeys(Input& in);                  // K, H / F1 and the Esc that closes the panel: work on every screen
    void updateWildlifeCalls(float dt);          // proximity calls: each animal calls when the photographer is near, from where it stands
    void refreshNearby();
    std::vector<NearbyEntry> nearby_;
    float nearbyTimer_ = 0.f;
    std::vector<audio::CallScheduler> callSched_;   // one per animal, same index as wild.animals()
    std::vector<audio::ClipHandle> callVoice_;      // the voice currently playing that animal's call (moved with it)
    std::vector<int> lastClip_;                     // the clip each animal used last, so it does not repeat it
    void stepFieldOnly(float dt);
    void applyQuality();             // preset -> render scale and shadow cascades, then resize the internal targets
    void resizeTargets();
    int appliedQuality_ = -1;
    bool appliedExtraLow_ = false;
    void bakeMapTexture();
    std::string trackedSpecies_;     // kept so tracking can fall back to the nearest animal of the species
    bool trackedViaNearest_ = false; // the current target was chosen by G, so the next G moves on to the next species instead of starting again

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
    int stepCount_ = 0;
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
    // Keeps the CPU from running more than one frame ahead of the GPU (even cadence, bounded latency). Sprint 3: the CPU used to wait for
    // the GPU to finish the previous frame before starting its own work, so CPU time and GPU time added up (about 15 + 60 ms on the Intel
    // UHD); it now waits only for the frame before that, so the two overlap. WL_OPT_OFF=overlap restores the old behaviour for A/B runs.
    GLsync frameFence_[2]{};
    int frameFenceIdx_ = 0;
    friend void drawHud(Game& g);
    friend void drawMenu(Game& g);
    friend void drawReview(Game& g);
    friend void drawJournal(Game& g);
    friend void drawSummary(Game& g);
    friend void drawPause(Game& g);
};

void applyUiStyle();
void drawHud(Game& g);
// Navigation drawing (game/nav_ui.cpp). Both draw from Game::nav and the live animal list.
void drawMinimap(Game& g, ImDrawList* d, float W, float H);
void drawFullMap(Game& g, ImDrawList* d, float W, float H);
void drawTrackerReadout(Game& g, ImDrawList* d, float W);
// A diamond (or an edge arrow) on the compass tape at the tracked animal's bearing; the tape spans +-60 degrees.
void drawCompassMarker(Game& g, ImDrawList* d, float cx, float y, float span);
void drawMenu(Game& g);
void drawReview(Game& g);
void drawJournal(Game& g);
void drawSummary(Game& g);
void drawPause(Game& g);
// Controls / Help (game/controls_ui.cpp): the panel (every binding, read from the live table), and the always-visible sound and help
// buttons in the top right corner of every screen.
void drawControlsPanel(Game& g);
void drawSoundAndHelpButtons(Game& g);

// Species notes shown in the journal; simplified summaries of the sources listed in-game.
struct FieldNote { const char* speciesId; const char* habitat; const char* behaviour; const char* source; };
const std::vector<FieldNote>& fieldNotes();

}  // namespace wl::game
