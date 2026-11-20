// Window, input mapping, timing. Gameplay consumes named actions, never raw key codes.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct GLFWwindow;

namespace wl {

enum class Action {
    MoveForward, MoveBack, MoveLeft, MoveRight, Sprint, Crouch,
    RaiseCamera, ShutterHalf, ShutterFull,
    LensNext, ZoomIn, ZoomOut,
    ShutterFaster, ShutterSlower, ApertureWider, ApertureNarrower, IsoUp, IsoDown,
    ExposureCompUp, ExposureCompDown, WbUp, WbDown, ModeCycle, AfMode, AfPointCycle,
    ManualFocusNear, ManualFocusFar,
    ToggleClipWarning, OpenReview, OpenJournal, Pause, ToggleDebug, EndExpedition,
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
    bool init(int w, int h, bool fullscreen, const char* title);
    void shutdown();
    bool shouldClose() const;
    void requestClose();
    // Polls events and rebuilds the frame's Input. `injected` lets the test driver press actions through the same path.
    void beginFrame(Input& in, const std::vector<Action>& injectedDown);
    void swap();
    void setMouseCaptured(bool captured);
    bool mouseCaptured() const { return captured_; }
    glm::ivec2 framebufferSize() const;
    GLFWwindow* window() const { return win_; }
    double time() const;
    float mouseSensitivity = 0.0022f;
private:
    GLFWwindow* win_ = nullptr;
    bool captured_ = false;
    double lastX_ = 0, lastY_ = 0;
    bool first_ = true;
    bool prev_[int(Action::Count)]{};
};

std::string findDataRoot();

}  // namespace wl
