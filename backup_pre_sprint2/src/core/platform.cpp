#include "core/platform.hpp"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <cstdio>
#include <filesystem>
#include <mutex>

#include "core/log.hpp"

// Ask hybrid-GPU laptops (the reference RTX 4050 machine has one) for the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace wl {

static FILE* gLog = nullptr;
static std::mutex gLogMutex;
void logInit(const std::string& path) { gLog = fopen(path.c_str(), "w"); }
void logWrite(const char* level, const char* text) {
    std::lock_guard lk(gLogMutex);
    fprintf(stderr, "[%s] %s\n", level, text);
    if (gLog) { fprintf(gLog, "[%s] %s\n", level, text); fflush(gLog); }
}

struct Binding { Action action; int key; bool mouse; };
static const Binding kBindings[] = {
    {Action::MoveForward, GLFW_KEY_W, false}, {Action::MoveBack, GLFW_KEY_S, false},
    {Action::MoveLeft, GLFW_KEY_A, false}, {Action::MoveRight, GLFW_KEY_D, false},
    {Action::Sprint, GLFW_KEY_LEFT_SHIFT, false}, {Action::Crouch, GLFW_KEY_LEFT_CONTROL, false},
    {Action::Crouch, GLFW_KEY_C, false},
    {Action::RaiseCamera, GLFW_MOUSE_BUTTON_RIGHT, true}, {Action::ShutterHalf, GLFW_KEY_F, false},
    {Action::ShutterFull, GLFW_MOUSE_BUTTON_LEFT, true},
    {Action::LensNext, GLFW_KEY_L, false}, {Action::ZoomIn, GLFW_KEY_E, false}, {Action::ZoomOut, GLFW_KEY_Q, false},
    {Action::ShutterFaster, GLFW_KEY_UP, false}, {Action::ShutterSlower, GLFW_KEY_DOWN, false},
    {Action::ApertureNarrower, GLFW_KEY_RIGHT, false}, {Action::ApertureWider, GLFW_KEY_LEFT, false},
    {Action::IsoUp, GLFW_KEY_PAGE_UP, false}, {Action::IsoDown, GLFW_KEY_PAGE_DOWN, false},
    {Action::ExposureCompUp, GLFW_KEY_EQUAL, false}, {Action::ExposureCompDown, GLFW_KEY_MINUS, false},
    {Action::WbUp, GLFW_KEY_RIGHT_BRACKET, false}, {Action::WbDown, GLFW_KEY_LEFT_BRACKET, false},
    {Action::ModeCycle, GLFW_KEY_M, false}, {Action::AfMode, GLFW_KEY_V, false}, {Action::AfPointCycle, GLFW_KEY_B, false},
    {Action::ManualFocusNear, GLFW_KEY_COMMA, false}, {Action::ManualFocusFar, GLFW_KEY_PERIOD, false},
    {Action::ToggleClipWarning, GLFW_KEY_Z, false}, {Action::OpenReview, GLFW_KEY_TAB, false}, {Action::OpenJournal, GLFW_KEY_J, false},
    {Action::Pause, GLFW_KEY_ESCAPE, false}, {Action::ToggleDebug, GLFW_KEY_F3, false}, {Action::EndExpedition, GLFW_KEY_F10, false},
};

static float gScroll = 0;

bool Platform::init(int w, int h, bool fullscreen, const char* title) {
    if (!glfwInit()) { logError("glfwInit failed"); return false; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#ifndef NDEBUG
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    GLFWmonitor* mon = fullscreen ? glfwGetPrimaryMonitor() : nullptr;
    win_ = glfwCreateWindow(w, h, title, mon, nullptr);
    if (!win_) { logError("Could not create an OpenGL 4.5 Core window. Update the GPU driver."); glfwTerminate(); return false; }
    glfwMakeContextCurrent(win_);
    if (!gladLoadGL((GLADloadfunc)glfwGetProcAddress)) { logError("gladLoadGL failed"); return false; }
    glfwSwapInterval(0);
    glfwSetScrollCallback(win_, [](GLFWwindow*, double, double y) { gScroll += float(y); });
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(win_, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    return true;
}
void Platform::shutdown() {
    if (win_) glfwDestroyWindow(win_);
    glfwTerminate();
}
bool Platform::shouldClose() const { return glfwWindowShouldClose(win_); }
void Platform::requestClose() { glfwSetWindowShouldClose(win_, GLFW_TRUE); }
void Platform::swap() { glfwSwapBuffers(win_); }
double Platform::time() const { return glfwGetTime(); }
glm::ivec2 Platform::framebufferSize() const { int w, h; glfwGetFramebufferSize(win_, &w, &h); return {w, h}; }

void Platform::setMouseCaptured(bool c) {
    if (c == captured_) return;
    captured_ = c;
    glfwSetInputMode(win_, GLFW_CURSOR, c ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    first_ = true;
}

void Platform::beginFrame(Input& in, const std::vector<Action>& injected) {
    glfwPollEvents();
    bool cur[int(Action::Count)]{};
    bool ui = ImGui::GetCurrentContext() && !captured_ && ImGui::GetIO().WantCaptureMouse;
    bool focused = glfwGetWindowAttrib(win_, GLFW_FOCUSED);
    if (focused)
        for (auto& b : kBindings) {
            bool d = b.mouse ? glfwGetMouseButton(win_, b.key) == GLFW_PRESS : glfwGetKey(win_, b.key) == GLFW_PRESS;
            if (b.mouse && ui) d = false;
            cur[int(b.action)] |= d;
        }
    for (Action a : injected) cur[int(a)] = true;
    for (int i = 0; i < int(Action::Count); i++) {
        in.down[i] = cur[i];
        in.pressed[i] = cur[i] && !prev_[i];
        in.released[i] = !cur[i] && prev_[i];
        prev_[i] = cur[i];
    }
    double x, y;
    glfwGetCursorPos(win_, &x, &y);
    in.mouseDelta = first_ ? glm::vec2(0) : glm::vec2(float(x - lastX_), float(y - lastY_));
    first_ = false;
    lastX_ = x; lastY_ = y;
    in.scroll = gScroll;
    gScroll = 0;
    in.wantCaptureMouse = ui;
}

std::string findDataRoot() {
    namespace fs = std::filesystem;
    for (const std::string& c : {std::string("."), std::string(".."), std::string("../.."), std::string(WL_ROOT)})
        if (fs::exists(c + "/assets/manifest.csv") && fs::exists(c + "/shaders")) return c;
    return ".";
}

}  // namespace wl
