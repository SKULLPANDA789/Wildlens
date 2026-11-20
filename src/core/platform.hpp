// Window, input mapping, timing. Gameplay consumes named actions, never raw key codes.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct GLFWwindow;

namespace wl {

enum class Action {
    MoveForward, MoveBack, MoveLeft, MoveRight, Sprint, Crouch,
    RaiseCamera, Focus, ShutterFull,   // Focus (F): one-shot manual focus on whatever is under the reticle. There is no autofocus and no half-press.
    LensNext, ZoomIn, ZoomOut,
    ShutterFaster, ShutterSlower, ApertureWider, ApertureNarrower, IsoUp, IsoDown,
    ExposureCompUp, ExposureCompDown, WbUp, WbDown, ModeCycle,
    ManualFocusNear, ManualFocusFar,   // fine adjustment of the focus ring (, and .)
    ToggleClipWarning, OpenReview, OpenJournal, Pause, ToggleDebug, EndExpedition,
    OpenMap, TrackNext, MinimapMode,   // navigation (M, T, N)
    PhotoSize,                         // cycle the photograph size (R)
    ToggleMute,                        // mute / unmute all sound (K)
    ShowControls,                      // open / close the controls panel (H or F1)
    TrackNearest,                      // find the nearest animal, then the next nearest (G)
    Count
};

struct Input {
    bool down[int(Action::Count)]{};
    bool pressed[int(Action::Count)]{};
    bool released[int(Action::Count)]{};
    glm::vec2 mouseDelta{0};
    float scroll = 0;
    bool wantCaptureMouse = false;
};

class Platform {
public:
    // `maximized`: open the window maximized, so it fills the screen's work area (above the taskbar) whatever the monitor size.
    bool init(int w, int h, bool fullscreen, const char* title, bool maximized = false);
    void shutdown();
    bool shouldClose() const;
    void requestClose();
    // Polls events and rebuilds the frame's Input. `injected` lets the test driver press actions through the same path.
    void beginFrame(Input& in, const std::vector<Action>& injectedDown);
    void swap();
    // Start-up loading screen: draws a plain progress bar (glClear only, no shaders, so it works before the renderer exists),
    // shows the stage in the title bar and pumps window messages. Called between loading stages so Windows never marks the
    // window "Not Responding" during the ~10 s of loading, and a click or a close request is handled.
    void loadingFrame(const char* stage, float fraction);
    void setMouseCaptured(bool captured);
    bool mouseCaptured() const { return captured_; }
    // Scripted (--auto) runs: physical keyboard, mouse buttons, mouse motion and scroll are ignored, so only injected
    // actions reach the game and a person touching the machine cannot change a result. Window events (resize, close) still
    // work, and the real cursor is not captured.
    void setScriptedInput(bool on) { scripted_ = on; }
    bool scriptedInput() const { return scripted_; }
    glm::ivec2 framebufferSize() const;
    GLFWwindow* window() const { return win_; }
    double time() const;
    float mouseSensitivity = 0.0022f;
private:
    GLFWwindow* win_ = nullptr;
    bool captured_ = false;
    bool scripted_ = false;
    double lastX_ = 0, lastY_ = 0;
    bool first_ = true;
    bool prev_[int(Action::Count)]{};
};

// The folder that holds assets/ and shaders/: the executable's own folder or its parent first (so an extracted package uses its
// own files wherever it is launched from), then the current directory and its parents, then the source tree of the build.
std::string findDataRoot();

// During start-up loading only (between the first and the last Platform::loadingFrame): handles pending window messages at most every
// 200 ms. Called by the asset loader, so a long loading stage never leaves the window unanswered. Does nothing once loading is over.
void loadingPulse();

}  // namespace wl
