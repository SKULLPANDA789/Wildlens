#include "core/platform.hpp"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif

#include "core/bindings.hpp"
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

// The binding table itself lives in core/bindings.cpp (pure, so the Controls panel and the tests read the same table). The key numbers
// there are GLFW's; this checks every one of them against GLFW's own macros, so a wrong number cannot compile.
static_assert(key::Comma == GLFW_KEY_COMMA && key::Minus == GLFW_KEY_MINUS && key::Period == GLFW_KEY_PERIOD && key::Equal == GLFW_KEY_EQUAL);
static_assert(key::A == GLFW_KEY_A && key::B == GLFW_KEY_B && key::C == GLFW_KEY_C && key::D == GLFW_KEY_D && key::E == GLFW_KEY_E && key::F == GLFW_KEY_F && key::G == GLFW_KEY_G &&
              key::H == GLFW_KEY_H && key::J == GLFW_KEY_J && key::K == GLFW_KEY_K && key::L == GLFW_KEY_L && key::M == GLFW_KEY_M && key::N == GLFW_KEY_N && key::Q == GLFW_KEY_Q &&
              key::R == GLFW_KEY_R && key::S == GLFW_KEY_S && key::T == GLFW_KEY_T && key::V == GLFW_KEY_V && key::W == GLFW_KEY_W && key::X == GLFW_KEY_X && key::Z == GLFW_KEY_Z);
static_assert(key::LeftBracket == GLFW_KEY_LEFT_BRACKET && key::RightBracket == GLFW_KEY_RIGHT_BRACKET && key::Escape == GLFW_KEY_ESCAPE && key::Tab == GLFW_KEY_TAB);
static_assert(key::Right == GLFW_KEY_RIGHT && key::Left == GLFW_KEY_LEFT && key::Down == GLFW_KEY_DOWN && key::Up == GLFW_KEY_UP && key::PageUp == GLFW_KEY_PAGE_UP && key::PageDown == GLFW_KEY_PAGE_DOWN);
static_assert(key::F1 == GLFW_KEY_F1 && key::F3 == GLFW_KEY_F3 && key::F10 == GLFW_KEY_F10 && key::LeftShift == GLFW_KEY_LEFT_SHIFT && key::LeftControl == GLFW_KEY_LEFT_CONTROL);
static_assert(key::MouseLeft == GLFW_MOUSE_BUTTON_LEFT && key::MouseRight == GLFW_MOUSE_BUTTON_RIGHT);

static float gScroll = 0;

bool Platform::init(int w, int h, bool fullscreen, const char* title, bool maximized) {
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
    if (maximized && !fullscreen) glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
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
    if (!scripted_) glfwSetInputMode(win_, GLFW_CURSOR, c ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    first_ = true;
}

void Platform::beginFrame(Input& in, const std::vector<Action>& injected) {
    glfwPollEvents();
    bool cur[int(Action::Count)]{};
    bool ui = !scripted_ && ImGui::GetCurrentContext() && !captured_ && ImGui::GetIO().WantCaptureMouse;
    bool focused = !scripted_ && glfwGetWindowAttrib(win_, GLFW_FOCUSED);
    if (focused)
        for (const Binding& b : bindings()) {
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
    in.mouseDelta = (first_ || scripted_) ? glm::vec2(0) : glm::vec2(float(x - lastX_), float(y - lastY_));
    first_ = false;
    lastX_ = x; lastY_ = y;
    in.scroll = scripted_ ? 0.f : gScroll;
    gScroll = 0;
    in.wantCaptureMouse = ui;
}

static GLFWwindow* gLoadingWin = nullptr;
static double gLastPulse = 0.0;
void loadingPulse() {
    if (!gLoadingWin) return;
    const double t = glfwGetTime();
    if (t - gLastPulse < .2) return;
    gLastPulse = t;
    glfwPollEvents();
}

void Platform::loadingFrame(const char* stage, float fraction) {
    gLoadingWin = fraction >= 1.f ? nullptr : win_;
    gLastPulse = glfwGetTime();
    char title[160];
    std::snprintf(title, sizeof title, "WILDLENS - loading: %s", stage);
    glfwSetWindowTitle(win_, title);
    int w = 0, h = 0;
    glfwGetFramebufferSize(win_, &w, &h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(.055f, .06f, .055f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (w > 0 && h > 0) {
        const int bw = w * 2 / 5, bh = std::max(6, h / 120), bx = (w - bw) / 2, by = h / 3;
        glEnable(GL_SCISSOR_TEST);
        glScissor(bx - 2, by - 2, bw + 4, bh + 4);
        glClearColor(.3f, .28f, .22f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(bx, by, int(bw * std::clamp(fraction, 0.f, 1.f)), bh);
        glClearColor(.91f, .64f, .28f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    }
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glfwSwapBuffers(win_);
    glfwPollEvents();
    if (fraction >= 1.f) glfwSetWindowTitle(win_, "WILDLENS");
}

std::string findDataRoot() {
    namespace fs = std::filesystem;
    auto ok = [](const fs::path& c) { std::error_code ec; return fs::exists(c / "assets" / "manifest.csv", ec) && fs::exists(c / "shaders", ec); };
#ifdef _WIN32
    wchar_t exe[4096];
    DWORD n = GetModuleFileNameW(nullptr, exe, 4096);
    if (n > 0 && n < 4096) {
        fs::path dir = fs::path(exe).parent_path();
        for (const fs::path& c : {dir, dir.parent_path()})
            if (ok(c)) return c.string();
    }
#endif
    for (const std::string& c : {std::string("."), std::string(".."), std::string("../.."), std::string(WL_ROOT)})
        if (ok(c)) return c;
    return ".";
}

}  // namespace wl
