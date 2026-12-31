// In-game UI. The viewfinder is drawn directly on the background draw list so it never steals input;
// panels use plain ImGui windows. No camera brand, logo, or copied industrial design.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "ui/controls/controls.hpp"
#include "engine/game.hpp"

namespace wl::game {

using namespace photo;

static ImFont* gFont = nullptr;
static ImFont* gBig = nullptr;
static ImFont* gMono = nullptr;
static ImFont* gHuge = nullptr;

static const ImU32 cInk = IM_COL32(236, 231, 217, 255);
static const ImU32 cDim = IM_COL32(190, 184, 165, 215);
static const ImU32 cAccent = IM_COL32(232, 164, 72, 255);
static const ImU32 cOk = IM_COL32(110, 225, 130, 255);
static const ImU32 cWarn = IM_COL32(240, 90, 70, 255);
static const ImVec4 vBg(0.055f, 0.06f, 0.055f, .94f);

void applyUiStyle() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    auto tryFont = [&](const char* path, float size) -> ImFont* {
        if (std::filesystem::exists(path)) return io.Fonts->AddFontFromFileTTF(path, size);
        return nullptr;
    };
    gFont = tryFont("C:/Windows/Fonts/segoeui.ttf", 18.f);
    if (!gFont) gFont = io.Fonts->AddFontDefault();
    gBig = tryFont("C:/Windows/Fonts/seguisb.ttf", 26.f);
    if (!gBig) gBig = gFont;
    gHuge = tryFont("C:/Windows/Fonts/segoeuil.ttf", 62.f);
    if (!gHuge) gHuge = gBig;
    gMono = tryFont("C:/Windows/Fonts/consola.ttf", 19.f);
    if (!gMono) gMono = gFont;
    io.FontDefault = gFont;
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 3.f;
    s.FrameRounding = 2.f;
    s.WindowBorderSize = 0.f;
    s.WindowPadding = ImVec2(18, 16);
    s.ItemSpacing = ImVec2(8, 7);
    s.FramePadding = ImVec2(10, 6);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = vBg;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_Text] = ImVec4(.925f, .905f, .85f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(.6f, .58f, .52f, 1);
    c[ImGuiCol_Button] = ImVec4(.17f, .17f, .14f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(.42f, .29f, .12f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(.6f, .41f, .16f, 1);
    c[ImGuiCol_Header] = ImVec4(.26f, .2f, .1f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(.42f, .29f, .12f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(.6f, .41f, .16f, 1);
    c[ImGuiCol_FrameBg] = ImVec4(.13f, .13f, .11f, 1);
    c[ImGuiCol_FrameBgHovered] = ImVec4(.2f, .19f, .15f, 1);
    c[ImGuiCol_CheckMark] = ImVec4(.91f, .64f, .28f, 1);
    c[ImGuiCol_PlotHistogram] = ImVec4(.91f, .64f, .28f, 1);
    c[ImGuiCol_Separator] = ImVec4(.3f, .28f, .22f, 1);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(.3f, .28f, .22f, 1);
}

static void textShadow(ImDrawList* d, ImFont* f, float sz, ImVec2 p, ImU32 col, const char* s) {
    d->AddText(f, sz, ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 200), s);
    d->AddText(f, sz, p, col, s);
}
static float textW(ImFont* f, float sz, const char* s) { return f->CalcTextSizeA(sz, 1e6f, 0.f, s).x; }

// A heading tape along the top of the field view.
static void drawCompass(ImDrawList* d, Game& g, float W) {
    float cx = W * .5f, y = 22.f, span = W * .32f;
    d->AddRectFilledMultiColor(ImVec2(cx - span, y - 8), ImVec2(cx, y + 26), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 0));
    d->AddRectFilledMultiColor(ImVec2(cx, y - 8), ImVec2(cx + span, y + 26), IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 90));
    // yaw 0 faces +Z = south in world axes (+X east, -Z north); bearing clockwise from north.
    float bearing = std::fmod(180.f - glm::degrees(g.yaw) + 720.f, 360.f);
    for (int b = 0; b < 360; b += 15) {
        float da = std::remainder(float(b) - bearing, 360.f);
        if (std::abs(da) > 60.f) continue;
        float x = cx + da / 60.f * span;
        float a = 1.f - std::abs(da) / 60.f;
        ImU32 col = IM_COL32(236, 231, 217, int(220 * a));
        bool major = b % 45 == 0;
        d->AddLine(ImVec2(x, y + 12), ImVec2(x, y + (major ? 2 : 8)), col, major ? 1.6f : 1.f);
        if (major) {
            const char* n = b == 0 ? "N" : b == 45 ? "NE" : b == 90 ? "E" : b == 135 ? "SE" : b == 180 ? "S" : b == 225 ? "SW" : b == 270 ? "W" : "NW";
            ImVec2 ts = gFont->CalcTextSizeA(16.f, 1e6f, 0, n);
            d->AddText(gFont, 16.f, ImVec2(x - ts.x * .5f, y + 12), col, n);
        }
    }
    d->AddTriangleFilled(ImVec2(cx - 5, y - 6), ImVec2(cx + 5, y - 6), ImVec2(cx, y + 1), cAccent);
    drawCompassMarker(g, d, cx, y, span);   // the tracked animal's bearing
}

static void drawObjectives(ImDrawList* d, Game& g) {
    float y = 56.f;
    textShadow(d, gFont, 16.f, ImVec2(22, y), cDim, "FIELD OBJECTIVES");
    y += 22;
    for (size_t i = 0; i < g.objectives.size(); i++) {
        auto& o = g.objectives[i];
        char b[160];
        bool tracked = g.trackedObjective == int(i);
        std::snprintf(b, sizeof b, "%s %s%s", o.done ? "[x]" : "[ ]", o.title.c_str(), tracked ? "   << tracking" : "");
        textShadow(d, gFont, 16.f, ImVec2(22, y), o.done ? cOk : tracked ? IM_COL32(255, 255, 255, 255) : cInk, b);
        y += 20;
    }
}

static void drawMeter(ImDrawList* d, float cx, float y, float offset) {
    // Classic -3..+3 EV bar. Offset = meter's opinion: positive means the shot is darker than metered mid-grey.
    float unit = 22.f;
    for (int i = -9; i <= 9; i++) {
        float x = cx + i * unit / 3.f;
        bool whole = i % 3 == 0;
        d->AddLine(ImVec2(x, y), ImVec2(x, y + (whole ? 10 : 5)), cDim, 1.f);
    }
    char b[8];
    for (int i = -3; i <= 3; i += 3) {
        std::snprintf(b, sizeof b, "%+d", i);
        if (i == 0) std::snprintf(b, sizeof b, "0");
        d->AddText(gFont, 13.f, ImVec2(cx + i * unit - 6, y + 11), cDim, b);
    }
    float off = std::clamp(-offset, -3.2f, 3.2f);
    float mx = cx + off * unit;
    ImU32 col = std::abs(offset) > 2.f ? cWarn : cAccent;
    d->AddTriangleFilled(ImVec2(mx - 6, y - 8), ImVec2(mx + 6, y - 8), ImVec2(mx, y - 1), col);
}

static void drawViewfinder(ImDrawList* d, Game& g, float W, float H) {
    const CameraRig& r = g.rig;
    // 3:2 sensor frame centred in the window; the rest is the viewfinder surround.
    float fw = H * 1.5f;
    float x0 = (W - fw) * .5f;
    if (x0 > 0) {
        d->AddRectFilled(ImVec2(0, 0), ImVec2(x0, H), IM_COL32(6, 6, 6, 255));
        d->AddRectFilled(ImVec2(x0 + fw, 0), ImVec2(W, H), IM_COL32(6, 6, 6, 255));
    }
    float frameX0 = std::max(x0, 0.f), frameW = std::min(fw, W);
    float barH = 72.f;
    // Thirds grid: very faint, helps composition without getting in the way.
    for (int i = 1; i < 3; i++) {
        float x = frameX0 + frameW * i / 3.f, y = H * i / 3.f;
        d->AddLine(ImVec2(x, 0), ImVec2(x, H - barH), IM_COL32(255, 255, 255, 26), 1.f);
        d->AddLine(ImVec2(frameX0, y), ImVec2(frameX0 + frameW, y), IM_COL32(255, 255, 255, 26), 1.f);
    }
    // The reticle: the centre of the frame, which is where F measures the distance. White while idle; amber while the lens is driving to
    // the measured distance; green once it has arrived; red for a moment if F found nothing to focus on.
    {
        const glm::vec2 uv = r.reticleUv();
        const ImVec2 c(frameX0 + uv.x * frameW, (1.f - uv.y) * H);
        ImU32 col = IM_COL32(255, 255, 255, 215);
        switch (r.focus) {
            case FocusState::Locked: col = cOk; break;
            case FocusState::Hunting: col = cAccent; break;
            case FocusState::Failed: col = cWarn; break;
            default: break;
        }
        const float s = 15.f, t = 5.f, th = 2.f;
        d->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x - s + t, c.y - s), col, th);
        d->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x - s, c.y - s + t), col, th);
        d->AddLine(ImVec2(c.x + s, c.y - s), ImVec2(c.x + s - t, c.y - s), col, th);
        d->AddLine(ImVec2(c.x + s, c.y - s), ImVec2(c.x + s, c.y - s + t), col, th);
        d->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x - s + t, c.y + s), col, th);
        d->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x - s, c.y + s - t), col, th);
        d->AddLine(ImVec2(c.x + s, c.y + s), ImVec2(c.x + s - t, c.y + s), col, th);
        d->AddLine(ImVec2(c.x + s, c.y + s), ImVec2(c.x + s, c.y + s - t), col, th);
        d->AddCircleFilled(c, 1.8f, col);
    }
    // Settings strip.
    float y = H - barH;
    d->AddRectFilled(ImVec2(frameX0, y), ImVec2(frameX0 + frameW, H), IM_COL32(4, 4, 4, 225));
    char b[64];
    float cy = y + 12;
    float x = frameX0 + 24;
    auto field = [&](const char* label, const char* value, float w, bool editable) {
        d->AddText(gFont, 13.f, ImVec2(x, cy - 6), cDim, label);
        d->AddText(gMono, 25.f, ImVec2(x, cy + 10), editable ? cAccent : cInk, value);
        x += w;
    };
    const char* modeN = r.s.mode == ExposureMode::Manual ? "M" : r.s.mode == ExposureMode::AperturePriority ? "A" : "S";
    field("MODE", modeN, 62, true);
    field("SHUTTER", shutterLabel(r.shutter()).c_str(), 112, r.s.mode != ExposureMode::AperturePriority);
    std::snprintf(b, sizeof b, "f/%.1f", r.aperture());
    field("APERTURE", b, 100, r.s.mode != ExposureMode::ShutterPriority);
    std::snprintf(b, sizeof b, "%d", int(r.iso()));
    field("ISO", b, 92, true);
    std::snprintf(b, sizeof b, "%+.1f", r.s.exposureComp);
    field("COMP", b, 86, true);
    std::snprintf(b, sizeof b, "%dK", int(r.s.wbKelvin));
    field("WB", b, 100, true);
    drawMeter(d, x + 90.f, y + 22.f, r.meterOffset);
    x += 200.f;
    std::snprintf(b, sizeof b, "%dmm", int(std::round(r.s.focal)));
    field("FOCAL", b, 112, true);
    // Focus readout: the distance the lens is focused at, and what the last F did. The label is always the camera's focus mode, "MF".
    const char* afN = r.focus == FocusState::Hunting ? "MF focusing" : r.focus == FocusState::Locked ? "MF set" : r.focus == FocusState::Failed ? (r.focusTooClose ? "MF too close" : "MF no subject") : "MF  (F)";
    if (r.focusM < 1000.f) std::snprintf(b, sizeof b, "%.1fm", r.focusM); else std::snprintf(b, sizeof b, "inf");
    d->AddText(gFont, 13.f, ImVec2(x, cy - 6), cDim, afN);
    d->AddText(gMono, 25.f, ImVec2(x, cy + 10), r.focus == FocusState::Locked ? cOk : r.focus == FocusState::Failed ? cWarn : cInk, b);
    float rEdge = frameX0 + frameW;
    if (x + 90.f < rEdge) {
        auto dof = depthOfField(r.s.focal, r.aperture(), r.focusM);
        if (dof.farM > 5000.f) std::snprintf(b, sizeof b, "DoF %.1f m-inf", dof.nearM);
        else std::snprintf(b, sizeof b, "DoF %.1f m", dof.farM - dof.nearM);
        d->AddText(gFont, 13.f, ImVec2(x + 88.f, cy - 6), cDim, "DEPTH");
        d->AddText(gFont, 16.f, ImVec2(x + 88.f, cy + 14), cInk, b);
    }
    // Lens name, top-left inside the frame. Warnings top-right.
    textShadow(d, gFont, 16.f, ImVec2(frameX0 + 18.f, 16.f), cDim, r.lens().name.c_str());
    float sw = float(1.f / r.shutter());
    if (r.shutter() > 1.f / std::max(r.s.focal, 1.f) && !g.crouched) {
        const char* warn = "Slow shutter for this lens: crouch to brace";
        textShadow(d, gFont, 16.f, ImVec2(frameX0 + frameW - textW(gFont, 16.f, warn) - 18.f, 16.f), cWarn, warn);
    } else if (g.crouched) {
        const char* braced = "Braced";
        textShadow(d, gFont, 16.f, ImVec2(frameX0 + frameW - textW(gFont, 16.f, braced) - 18.f, 16.f), cOk, braced);
    }
    (void)sw;
    // Side guide in the surround, only if there is room.
    if (x0 > 170.f) {
        const char* lines[] = {"Click  shoot", "F  focus on the reticle", "Scroll/Q/E  zoom", "L  change lens", "Arrows  shutter/aperture", "PgUp/PgDn  ISO", "-/+  compensation", "[ ]  white balance", "R  photo size", "X  exposure mode", ", .  fine focus", "Z  clipped highlights", "Ctrl  crouch"};
        float ly = 30.f;
        for (auto* s : lines) { d->AddText(gFont, 14.f, ImVec2(12, ly), IM_COL32(150, 145, 130, 200), s); ly += 19.f; }
    }
}

static void drawDebug(ImDrawList* d, Game& g, float W) {
    auto& t = g.renderer.timers;
    auto& s = g.renderer.stats;
    char b[512];
    std::snprintf(b, sizeof b,
                  "%.0f fps  %.2f ms | cpu %.2f | gpu %.2f\nshadow %.2f refl %.2f pre %.2f ao %.2f opaque %.2f water %.2f post %.2f\ndraws %d  instances %d  trees %d  grass patches %d  tris %.2fM  animals %d\ntex %.0f MB  est. VRAM %.0f MB  EV %.1f",
                  g.fps, 1000.f / std::max(g.fps, 1.f), g.cpuMs, g.gpuMs, t.shadow.ms(), t.reflection.ms(), t.prepass.ms(), t.ssao.ms(), t.opaque.ms(), t.water.ms(), t.post.ms(), s.drawCalls, s.instances, s.visibleTrees, s.grassPatches, s.triangles / 1e6f, s.animalsDrawn,
                  gl::Texture::totalBytes / 1e6f, g.renderer.vramEstimate() / 1e6f, g.renderer.meterEv100());
    ImVec2 p(W - 640.f, 44.f);
    d->AddRectFilled(ImVec2(p.x - 8, p.y - 6), ImVec2(p.x + 630, p.y + 84), IM_COL32(0, 0, 0, 160));
    d->AddText(gMono, 16.f, p, IM_COL32(190, 240, 190, 255), b);
}

// While a photograph renders: the frame as it was when the shutter fired, dimmed, with a progress panel.
static void drawCaptureOverlay(ImDrawList* d, Game& g, float W, float H) {
    if (g.freezeReady) d->AddImage((ImTextureID)(intptr_t)g.freezeTex.id, ImVec2(0, 0), ImVec2(W, H), ImVec2(0, 1), ImVec2(1, 0), IM_COL32(120, 120, 120, 255));
    else d->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(8, 8, 8, 255));
    const float pw = 560.f, ph = 150.f, x = (W - pw) * .5f, y = H * .5f - ph * .5f;
    d->AddRectFilled(ImVec2(x, y), ImVec2(x + pw, y + ph), IM_COL32(8, 10, 8, 232), 6.f);
    d->AddRect(ImVec2(x, y), ImVec2(x + pw, y + ph), IM_COL32(236, 231, 217, 90), 6.f, 0, 1.4f);
    const auto& res = photo::captureResolutions();
    textShadow(d, gBig, 26.f, ImVec2(x + 22, y + 14), cInk, "Developing photograph");
    textShadow(d, gFont, 16.f, ImVec2(x + 22, y + 50), cDim, (g.captureStatus() + "   |   " + res[size_t(g.captureResolution)].name).c_str());
    float p = std::clamp(g.captureProgress(), 0.f, 1.f);
    d->AddRectFilled(ImVec2(x + 22, y + 82), ImVec2(x + pw - 22, y + 98), IM_COL32(40, 40, 34, 255), 3.f);
    d->AddRectFilled(ImVec2(x + 22, y + 82), ImVec2(x + 22 + (pw - 44) * p, y + 98), cAccent, 3.f);
    char b[160];
    float el = g.captureElapsedS();
    if (p > .03f) std::snprintf(b, sizeof b, "%.0f %%   %.0f s elapsed, about %.0f s to go   |   Esc cancels", p * 100.f, el, el * (1.f - p) / p);
    else std::snprintf(b, sizeof b, "%.0f %%   Esc cancels", p * 100.f);
    textShadow(d, gFont, 16.f, ImVec2(x + 22, y + 112), cDim, b);
}

void drawHud(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    if (g.captureBusy()) { drawCaptureOverlay(d, g, W, H); return; }
    if (g.rig.raised) {
        drawViewfinder(d, g, W, H);
    } else {
        drawCompass(d, g, W);
        drawObjectives(d, g);
        if (!g.mapOpen) {
            drawMinimap(g, d, W, H);
            drawTrackerReadout(g, d, W);
        }
        // Disturbance cue: a calm, one-line field note instead of a gauge floating over the animal.
        const wildlife::Animal* worst = nullptr;
        for (auto& a : g.wild.animals())
            if (a.distToPlayer < 180.f && a.dist.level > .2f && (!worst || a.dist.level > worst->dist.level)) worst = &a;
        if (worst) {
            std::string note = worst->dist.awareness == wildlife::Awareness::Flee ? worst->sp->name + " is moving off because of you. Back away, let it settle."
                               : worst->dist.awareness == wildlife::Awareness::Alert ? worst->sp->name + " has noticed you. Hold still or crouch."
                                                                                     : worst->sp->name + " is glancing around. Take it slowly.";
            textShadow(d, gFont, 18.f, ImVec2(W * .5f - textW(gFont, 18.f, note.c_str()) * .5f, H - 88.f), worst->dist.awareness == wildlife::Awareness::Flee ? cWarn : cAccent, note.c_str());
        }
        // Built from the live binding table (game/controls.cpp), so the legend can never name a key that is not bound.
        static const std::string legend = fieldLegend();
        textShadow(d, gFont, 15.f, ImVec2(22, H - 32.f), IM_COL32(215, 211, 195, 215), legend.c_str());
    }
    if (g.hintTimer > 0.f && !g.hintText.empty()) {
        int a = int(std::clamp(g.hintTimer, 0.f, 1.f) * 255.f);
        ImVec2 ts = gFont->CalcTextSizeA(19.f, 1e6f, 0, g.hintText.c_str());
        float y = g.rig.raised ? H - 112.f : H - 120.f;
        d->AddRectFilled(ImVec2(W * .5f - ts.x * .5f - 14, y - 6), ImVec2(W * .5f + ts.x * .5f + 14, y + ts.y + 6), IM_COL32(0, 0, 0, a * 150 / 255), 3.f);
        d->AddText(gFont, 19.f, ImVec2(W * .5f - ts.x * .5f, y), IM_COL32(236, 231, 217, a), g.hintText.c_str());
    }
    if (g.mapOpen) drawFullMap(g, d, W, H);
    if (g.captureFlash > 0.f) d->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, int(g.captureFlash * 255.f)));
    if (g.debugOverlay) drawDebug(d, g, W);
}

static void centerWindow(ImVec2 size) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - size.x) * .5f, (io.DisplaySize.y - size.y) * .5f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
}
static const ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

void drawMenu(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(60, 60), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(470, io.DisplaySize.y - 120.f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(.86f);
    ImGui::Begin("menu", nullptr, kPanel);
    ImGui::PushFont(gHuge);
    ImGui::TextUnformatted("WILDLENS");
    ImGui::PopFont();
    ImGui::TextDisabled("Wildlife photography in the Highland glen");
    ImGui::Dummy(ImVec2(0, 14));
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Weather"); ImGui::PopFont();   // the light is always daylight; only the weather is a choice
    static int choice = 0;
    for (int i = 0; i < world::Environment::kWeatherCount; i++) {
        if (ImGui::RadioButton(world::Environment::weatherName(i), choice == i)) {
            choice = i;
            g.world.env.setWeatherPreset(i);
            g.world.env.update(0);
            g.renderer.updateSky(g.world.env, true);
        }
    }
    ImGui::TextWrapped("%s", world::Environment::weatherNote(choice));
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Your objective"); ImGui::PopFont();
    ImGui::TextWrapped("Document the red deer herd and its neighbours: find them, read their behaviour, and make a photograph worth keeping. Good field craft counts. An animal you did not disturb is a better picture.");
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Graphics quality"); ImGui::PopFont();
    const char* q[] = {"Extra Low (half resolution)", "Low", "Medium", "High"};
    ImGui::SetNextItemWidth(260);
    if (ImGui::BeginCombo("##q", q[g.presetIndex()])) {
        for (int i = 0; i < 4; i++) if (ImGui::Selectable(q[i], g.presetIndex() == i)) g.setPresetIndex(i);
        ImGui::EndCombo();
    }
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Photograph size"); ImGui::PopFont();
    {
        const auto& res = photo::captureResolutions();
        ImGui::SetNextItemWidth(260);
        if (ImGui::BeginCombo("##ps", res[size_t(g.captureResolution)].name)) {
            for (int i = 0; i < int(res.size()); i++) if (ImGui::Selectable(res[size_t(i)].name, g.captureResolution == i)) g.captureResolution = i;
            ImGui::EndCombo();
        }
    }
    ImGui::Dummy(ImVec2(0, 14));
    if (ImGui::Button("Enter the glen", ImVec2(-1, 48))) g.startExpedition(choice);
    if (ImGui::Button("Controls and help  (H)", ImVec2(-1, 34))) g.setControlsOpen(true);
    if (ImGui::Button("Quit", ImVec2(-1, 34))) g.wantExit = true;
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.55f, .53f, .47f, 1));
    ImGui::TextWrapped("Terrain and land cover of Glen Affric, Scotland. Contains modified Copernicus Sentinel data 2024. Copernicus DEM GLO-30: DLR and Airbus, provided under COPERNICUS by the EU and ESA. Scans: Poly Haven (CC0).");
    ImGui::PopStyleColor();
    if (!g.assetError.empty()) { ImGui::Separator(); ImGui::TextColored(ImVec4(1, .4f, .3f, 1), "%s", g.assetError.c_str()); }
    ImGui::End();
}

static void histogram(ImDrawList* d, ImVec2 p, ImVec2 size, const float* h) {
    d->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), IM_COL32(20, 20, 18, 255));
    for (int i = 0; i < 256; i++) {
        float x = p.x + size.x * i / 255.f;
        float v = h[i] * size.y;
        d->AddLine(ImVec2(x, p.y + size.y), ImVec2(x, p.y + size.y - v), IM_COL32(210, 205, 190, 220), std::max(1.f, size.x / 256.f));
    }
    if (h[255] > .02f) d->AddRectFilled(ImVec2(p.x + size.x - 4, p.y), ImVec2(p.x + size.x, p.y + size.y), cWarn);
    if (h[0] > .02f) d->AddRectFilled(p, ImVec2(p.x + 4, p.y + size.y), cWarn);
}

void drawReview(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(.985f);
    ImGui::Begin("review", nullptr, kPanel);
    if (g.photos.empty()) { ImGui::TextUnformatted("No frames yet."); ImGui::End(); return; }
    g.reviewIndex = std::clamp(g.reviewIndex, 0, int(g.photos.size()) - 1);
    auto& p = g.photos[g.reviewIndex];
    float panelW = 450.f;
    float availW = io.DisplaySize.x - panelW - 54.f, availH = io.DisplaySize.y - 124.f;
    float imW = std::min(availW, availH * 1.5f), imH = imW / 1.5f;
    ImGui::BeginChild("photo", ImVec2(availW, 0));
    if (p.texture) {
        ImVec2 cur = ImGui::GetCursorScreenPos();
        ImGui::Image((ImTextureID)(intptr_t)p.texture->id, ImVec2(imW, imH), ImVec2(0, 1), ImVec2(1, 0));
        (void)cur;
    } else {
        ImGui::Dummy(ImVec2(imW, imH));
        ImGui::TextDisabled("Older frame: open the file on disk.");
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (ImGui::Button("< Prev", ImVec2(90, 34)) && g.reviewIndex > 0) g.reviewIndex--;
    ImGui::SameLine();
    if (ImGui::Button("Next >", ImVec2(90, 34)) && g.reviewIndex + 1 < int(g.photos.size())) g.reviewIndex++;
    ImGui::SameLine();
    ImGui::Text("Frame %d of %d", g.reviewIndex + 1, int(g.photos.size()));
    ImGui::SameLine();
    if (ImGui::Button("Back to field (Tab)", ImVec2(200, 34))) { g.screen = Screen::Field; g.platform_->setMouseCaptured(true); }
    ImGui::SameLine();
    if (ImGui::Button("End expedition", ImVec2(160, 34))) { g.screen = Screen::Summary; }
    ImGui::TextDisabled("%s", p.saved ? p.filePath.c_str() : "Not saved: the photo folder could not be created.");
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("info", ImVec2(panelW, 0));
    ImGui::PushFont(gBig);
    ImGui::TextUnformatted(p.subjectName.empty() ? "Landscape" : p.subjectName.c_str());
    ImGui::PopFont();
    if (p.measure.hasSubject) ImGui::TextDisabled("%s, %.0f m away", p.measure.behaviour.c_str(), p.measure.distanceM);
    ImGui::PushFont(gMono);
    ImGui::Text("%s  f/%.1f  ISO %d  %dmm", shutterLabel(p.shutter).c_str(), p.aperture, int(p.iso), int(p.focal + .5f));
    ImGui::PopFont();
    ImGui::TextDisabled("%s  %dK  EV %.1f  %+.1f comp  focus %.1f m", p.lensName.c_str(), int(p.wb), p.ev, p.exposureComp, p.focusM);
    ImVec2 hp = ImGui::GetCursorScreenPos();
    histogram(ImGui::GetWindowDrawList(), hp, ImVec2(panelW - 24, 64), p.histogram);
    ImGui::Dummy(ImVec2(panelW - 24, 68));
    ImGui::Separator();
    ImGui::PushFont(gBig);
    char st[16] = {};
    for (int i = 0; i < 5; i++) st[i] = i < p.eval.stars ? '*' : '-';
    ImGui::Text("%d / 100   %s", p.eval.overall, st);
    ImGui::PopFont();
    ImGui::TextWrapped("%s", p.eval.headline.c_str());
    ImGui::Separator();
    for (auto& r : p.eval.rows) {
        ImGui::Text("%s", r.label.c_str());
        ImGui::SameLine(112);
        ImU32 col = r.score >= 75 ? cOk : r.score >= 45 ? cAccent : cWarn;
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
        ImGui::ProgressBar(r.score / 100.f, ImVec2(panelW - 170, 14), "");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::Text("%d", r.score);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.72f, .7f, .63f, 1));
        ImGui::TextWrapped("%s", r.note.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::End();
}

const std::vector<FieldNote>& fieldNotes() {
    static const std::vector<FieldNote> notes = {
        {"RedDeerStag", "Open moorland and hillsides, sheltering in woodland in hard weather.", "Stags hold hinds and roar during the autumn rut, from about late September. Give them extra room.", "Wikipedia: Red deer; NatureScot deer guidance"},
        {"RedDeerHind", "Moorland and open woodland. Hinds and young form groups for much of the year.", "Led by an older hind; the group watches, then moves off together if disturbed.", "Wikipedia: Red deer"},
        {"RedDeerCalf", "Keeps with the hind group, usually born around May to June.", "Calves stay close to their mothers through the first year.", "Wikipedia: Red deer"},
        {"Fox", "Very adaptable: woodland edge, moor, farmland, and towns.", "Often active around dusk and dawn. Forages alone for small mammals, insects, and fruit.", "Wikipedia: Red fox"},
        {"MountainHare", "Upland heather moor and hills. Britain's native hare, grey-brown in summer, white in winter.", "Rests in shallow scrapes and relies on stillness, then bolts at speed.", "Wikipedia: Mountain hare"},
        {"Heron", "Lochs, rivers, and estuaries.", "Stands or stalks slowly in shallow water, then strikes at fish with a sudden lunge.", "Wikipedia: Grey heron"},
        {"Mallard", "Almost any fresh water, including Highland lochs.", "A dabbling duck: tips forward to feed from just below the surface.", "Wikipedia: Mallard"},
        {"Ptarmigan", "High Scottish mountains and rocky summits, above the heather line.", "Well camouflaged and sits tight; plumage changes through the seasons.", "Wikipedia: Rock ptarmigan"},
        // Introduced safari wildlife: not Scottish, placed in the reserve on purpose (world/reserve.cpp).
        {"Elephant", "SAFARI, NOT NATIVE. African savanna and woodland, always near water. Here: the western shore of the loch.", "Family herds come to the shore to drink and wade; they rumble, and may trumpet when alarmed. An elephant turns to face an intruder and holds its ground, ambling off only if crowded: stay well back.", "Wikipedia: African bush elephant. 3D model: African Elephant Bull by AnimalAnimator.com, CC BY 4.0"},
        {"Zebra", "SAFARI, NOT NATIVE. African grassland, always in groups. Here: the open plain west of the trailhead.", "Plains zebras graze in a herd, bark to each other, and bolt together when one gives the alarm.", "Wikipedia: Plains zebra. 3D model from a photograph, Equus burchelli (LM392) by Auckland Museum Collections, CC BY 2.0"},
    };
    return notes;
}

void drawJournal(Game& g) {
    centerWindow(ImVec2(820, 640));
    ImGui::Begin("journal", nullptr, kPanel);
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Field journal"); ImGui::PopFont();
    ImGui::TextDisabled("Facts are simplified from the listed sources. Animal behaviour in this simulation is simplified gameplay.");
    ImGui::Separator();
    ImGui::BeginChild("notes", ImVec2(0, -48));
    for (auto& n : fieldNotes()) {
        bool seen = g.sighted.count(n.speciesId) > 0;
        const wildlife::Species* sp = nullptr;
        for (auto& s : g.wild.species()) if (s.id == n.speciesId) sp = &s;
        if (!sp) continue;
        ImGui::PushFont(gBig);
        if (seen) ImGui::TextUnformatted(sp->name.c_str()); else ImGui::TextDisabled("%s (not yet photographed)", sp->name.c_str());
        ImGui::PopFont();
        ImGui::TextDisabled("%s", sp->latin.c_str());
        ImGui::TextWrapped("Habitat: %s", n.habitat);
        ImGui::TextWrapped("Behaviour: %s", n.behaviour);
        ImGui::TextDisabled("Source: %s", n.source);
        if (seen) ImGui::Text("Best frame: %d / 100", g.speciesBest[n.speciesId]);
        ImGui::Dummy(ImVec2(0, 8));
    }
    ImGui::EndChild();
    if (ImGui::Button("Close (J)", ImVec2(160, 34))) { g.screen = Screen::Field; g.platform_->setMouseCaptured(true); }
    ImGui::End();
}

void drawPause(Game& g) {
    centerWindow(ImVec2(440, 596));
    ImGui::Begin("pause", nullptr, kPanel);
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Paused"); ImGui::PopFont();
    ImGui::Separator();
    if (ImGui::Button("Resume (Esc)", ImVec2(-1, 40))) { g.screen = Screen::Field; g.platform_->setMouseCaptured(true); }
    if (ImGui::Button("Review photographs", ImVec2(-1, 40)) && !g.photos.empty()) g.screen = Screen::Review;
    if (ImGui::Button("Journal", ImVec2(-1, 40))) g.screen = Screen::Journal;
    if (ImGui::Button("Controls and help  (H)", ImVec2(-1, 40))) g.setControlsOpen(true);
    if (ImGui::Button(g.soundMuted() ? "Turn sound on  (K)" : "Mute sound  (K)", ImVec2(-1, 40))) g.toggleMute();
    if (ImGui::Button("End expedition", ImVec2(-1, 40))) g.screen = Screen::Summary;
    if (ImGui::Button("Restart expedition", ImVec2(-1, 40))) { g.photos.clear(); g.sighted.clear(); g.speciesBest.clear(); g.startExpedition(g.preset); }
    ImGui::Dummy(ImVec2(0, 4));
    float sens = g.platform_->mouseSensitivity * 1000.f;
    ImGui::SetNextItemWidth(200);
    if (ImGui::SliderFloat("Mouse", &sens, .5f, 5.f, "%.1f")) g.platform_->mouseSensitivity = sens / 1000.f;
    const char* q[] = {"Extra Low (half resolution)", "Low", "Medium", "High"};
    ImGui::SetNextItemWidth(260);
    {
        int pi = g.presetIndex();
        if (ImGui::Combo("Quality", &pi, q, 4)) g.setPresetIndex(pi);
    }
    {
        const auto& res = photo::captureResolutions();
        ImGui::SetNextItemWidth(260);
        if (ImGui::BeginCombo("Photo size", res[size_t(g.captureResolution)].name)) {
            for (int i = 0; i < int(res.size()); i++) if (ImGui::Selectable(res[size_t(i)].name, g.captureResolution == i)) g.captureResolution = i;
            ImGui::EndCombo();
        }
    }
    if (ImGui::Button("Quit to desktop", ImVec2(-1, 36))) g.wantExit = true;
    ImGui::End();
}

void drawSummary(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    centerWindow(ImVec2(std::min(io.DisplaySize.x - 80.f, 1120.f), std::min(io.DisplaySize.y - 60.f, 760.f)));
    ImGui::Begin("summary", nullptr, kPanel);
    ImGui::PushFont(gBig); ImGui::TextUnformatted("Expedition summary"); ImGui::PopFont();
    ImGui::Separator();
    int done = 0;
    for (auto& o : g.objectives) done += o.done;
    ImGui::Text("Frames taken: %d    Objectives: %d of %d", int(g.photos.size()), done, int(g.objectives.size()));
    int disturbed = 0, stars5 = 0;
    for (auto& p : g.photos) {
        if (p.measure.disturbance > .75f) disturbed++;
        if (p.eval.stars >= 4) stars5++;
    }
    ImGui::Text("Strong frames (4+ stars): %d    Animals photographed while disturbed: %d", stars5, disturbed);
    if (disturbed == 0 && !g.photos.empty()) ImGui::TextColored(ImVec4(.45f, .9f, .5f, 1), "Clean field craft: you left every animal as you found it.");
    else if (disturbed > 0) ImGui::TextColored(ImVec4(.95f, .65f, .3f, 1), "Next time, approach more slowly and give animals more room.");
    ImGui::Separator();
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 430);
    for (auto& o : g.objectives) {
        ImGui::TextColored(o.done ? ImVec4(.45f, .9f, .5f, 1) : ImVec4(.7f, .68f, .6f, 1), "%s %s", o.done ? "[x]" : "[ ]", o.title.c_str());
        if (o.bestScore > 0) { ImGui::SameLine(); ImGui::TextDisabled("best %d", o.bestScore); }
        else ImGui::TextDisabled("    %s", o.hint.c_str());
    }
    ImGui::NextColumn();
    // Portfolio: best frame per species.
    std::map<std::string, const photo::Photo*> best;
    for (auto& p : g.photos) {
        if (p.subjectSpeciesId.empty()) continue;
        auto& b = best[p.subjectSpeciesId];
        if (!b || p.eval.overall > b->eval.overall) b = &p;
    }
    ImGui::TextDisabled("Portfolio: best frame of each species");
    int shown = 0;
    for (auto& [k, p] : best) {
        if (p->texture) {
            ImGui::Image((ImTextureID)(intptr_t)p->texture->id, ImVec2(198, 132), ImVec2(0, 1), ImVec2(1, 0));
            if (++shown % 3 != 0) ImGui::SameLine();
        }
    }
    ImGui::Columns(1);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 60);
    if (ImGui::Button("Keep exploring", ImVec2(180, 40))) { g.screen = Screen::Field; g.platform_->setMouseCaptured(true); }
    ImGui::SameLine();
    if (ImGui::Button("New expedition", ImVec2(180, 40))) { g.photos.clear(); g.sighted.clear(); g.speciesBest.clear(); g.startExpedition(g.preset); }
    ImGui::SameLine();
    if (ImGui::Button("Quit", ImVec2(120, 40))) g.wantExit = true;
    ImGui::End();
}

}  // namespace wl::game
