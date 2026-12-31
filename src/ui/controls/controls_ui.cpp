// The Controls / Help panel and the sound and help buttons (safari sprint).
//
// The panel lists every key and mouse button, read from the live binding table (core/bindings.cpp) through the control table
// (game/controls.cpp), so it cannot show a key that is not bound or leave out one that is. It opens with H or F1, the "?" button,
// or the Controls buttons on the start and pause screens, and closes with the same keys, Esc, or its own button. High contrast,
// 18 px text, one scroll area (mouse wheel, arrow keys, Page Up/Down) for small windows.
//
// The two buttons in the top right corner are drawn on every screen: the speaker (K) mutes and unmutes all sound; the "?" (H) opens
// the panel. A crossed-out speaker and the words "SOUND OFF" make the muted state obvious at a glance.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "ui/controls/controls.hpp"
#include "engine/game.hpp"

namespace wl::game {

namespace {

const ImU32 kInk = IM_COL32(244, 240, 228, 255), kDim = IM_COL32(205, 199, 180, 255), kAccent = IM_COL32(240, 176, 84, 255);
const ImU32 kChipBg = IM_COL32(48, 44, 34, 255), kChipEdge = IM_COL32(150, 134, 96, 255), kPanelBg = IM_COL32(14, 16, 14, 244);

// One key, drawn as a key cap. Returns the width used.
float drawChip(ImDrawList* d, ImVec2 p, const std::string& label, bool soft) {
    const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
    const float padX = 8.f, padY = 2.f;
    const ImVec2 a(p.x, p.y), b(p.x + ts.x + 2.f * padX, p.y + ts.y + 2.f * padY);
    d->AddRectFilled(a, b, soft ? IM_COL32(32, 34, 30, 255) : kChipBg, 5.f);
    d->AddRect(a, b, soft ? IM_COL32(110, 108, 94, 255) : kChipEdge, 5.f, 0, 1.4f);
    d->AddText(ImVec2(p.x + padX, p.y + padY), soft ? kDim : kInk, label.c_str());
    return b.x - a.x;
}

// The key caps of an action (and its non-key alternative, such as the mouse wheel), wrapping to the next line if the column is narrow.
void drawKeys(const ControlEntry& e, float columnWidth) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight() + 8.f;
    float x = 0.f, y = 0.f;
    auto put = [&](const std::string& s, bool soft) {
        const float w = ImGui::CalcTextSize(s.c_str()).x + 16.f;
        if (x > 0.f && x + w > columnWidth) { x = 0.f; y += lineH + 2.f; }
        drawChip(d, ImVec2(origin.x + x, origin.y + y), s, soft);
        x += w + 6.f;
    };
    const auto keys = keysFor(e.action);
    if (keys.empty()) put("(unbound)", true);
    for (size_t i = 0; i < keys.size(); i++) {
        // Keys bound to the same action are alternatives ("Ctrl or C"), not a chord: say so.
        if (i > 0) {
            const float w = ImGui::CalcTextSize("or").x + 8.f;
            if (x > 0.f && x + w > columnWidth) { x = 0.f; y += lineH + 2.f; }
            d->AddText(ImVec2(origin.x + x, origin.y + y + 2.f), kDim, "or");
            x += w;
        }
        put(keys[i], false);
    }
    if (e.also && e.also[0]) put(e.also, true);
    ImGui::Dummy(ImVec2(columnWidth, y + lineH));
}

void drawGroup(ControlGroup group, float keyColumn) {
    ImGui::SetWindowFontScale(1.08f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kAccent));
    ImGui::TextUnformatted(controlGroupName(group));
    ImGui::PopStyleColor();
    ImGui::SetWindowFontScale(1.f);
    ImGui::Separator();
    char id[40];
    std::snprintf(id, sizeof id, "##grp%d", int(group));
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_PadOuterX)) return;
    ImGui::TableSetupColumn("keys", ImGuiTableColumnFlags_WidthFixed, keyColumn);
    ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
    for (const ControlEntry& e : controlEntries()) {
        if (e.group != group) continue;
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        drawKeys(e, keyColumn - 8.f);
        ImGui::TableSetColumnIndex(1);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kInk));
        ImGui::AlignTextToFramePadding();
        ImGui::TextWrapped("%s", e.what);
        ImGui::PopStyleColor();
    }
    ImGui::EndTable();
    ImGui::Dummy(ImVec2(0, 10));
}

}  // namespace

void drawControlsPanel(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    // Dim whatever is behind the panel.
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 165));
    const float pw = std::min(W - 24.f, 1180.f), ph = std::min(H - 24.f, 820.f);
    ImGui::SetNextWindowPos(ImVec2((W - pw) * .5f, (H - ph) * .5f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(pw, ph), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(kPanelBg));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(kChipEdge));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
    ImGui::Begin("controls", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Header: title, the two ways out, and the sound switch (so the panel is useful with the cursor free).
    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextUnformatted("Controls and help");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine(pw - 460.f);
    const bool muted = g.soundMuted();
    if (ImGui::Button(muted ? "Sound is OFF  -  turn on (K)" : "Sound is on  -  mute (K)", ImVec2(250, 32))) g.toggleMute();
    ImGui::SameLine();
    if (ImGui::Button("Close (H / Esc)", ImVec2(160, 32))) g.setControlsOpen(false);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kDim));
    ImGui::TextWrapped("These are the keys and buttons the game uses right now. Hold Shift with W to sprint. Press K at any time to mute or unmute everything, H or F1 to bring this panel back.");
    ImGui::PopStyleColor();
    ImGui::Separator();

    // Body: one scroll area. Wide windows put the groups in two columns, narrow ones in one.
    ImGui::BeginChild("controls_scroll", ImVec2(0, 0), false, ImGuiWindowFlags_NoSavedSettings);
    if (g.controlsJustOpened) { ImGui::SetScrollY(0.f); g.controlsJustOpened = false; }   // always open at the top
    if (g.controlsScroll >= 0.f) ImGui::SetScrollY(g.controlsScroll);   // scripted runs only
    else if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        const float line = 44.f;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ImGui::SetScrollY(ImGui::GetScrollY() + line);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) ImGui::SetScrollY(ImGui::GetScrollY() - line);
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) ImGui::SetScrollY(ImGui::GetScrollY() + ph * .7f);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) ImGui::SetScrollY(ImGui::GetScrollY() - ph * .7f);
    }
    const bool twoColumns = pw >= 900.f;
    const float keyColumn = twoColumns ? 232.f : 280.f;
    using G = ControlGroup;
    if (twoColumns) {
        if (ImGui::BeginTable("##cols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            for (G grp : {G::Movement, G::Camera, G::Focus, G::Photography}) drawGroup(grp, keyColumn);
            ImGui::TableSetColumnIndex(1);
            for (G grp : {G::Exposure, G::Navigation, G::Interface}) drawGroup(grp, keyColumn);
            ImGui::EndTable();
        }
    } else {
        for (G grp : {G::Movement, G::Camera, G::Focus, G::Photography, G::Exposure, G::Navigation, G::Interface}) drawGroup(grp, keyColumn);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kDim));
    ImGui::TextWrapped("Reading a wild animal: it first looks up (alert), then moves away (withdrawing), then runs. Moving slowly, crouching and staying downwind let you get closer before it reacts. Introduced safari animals (elephant, zebra) react on their own terms: see the field journal (J).");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::EndChild();
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

// --- the two corner buttons ---------------------------------------------------------------------------------------------
namespace {

// Speaker icon: a small box and horn, then sound waves (on) or a cross (off).
void drawSpeaker(ImDrawList* d, ImVec2 c, float s, bool muted, ImU32 col) {
    const ImVec2 horn[5] = {ImVec2(c.x - s * .55f, c.y - s * .2f), ImVec2(c.x - s * .25f, c.y - s * .2f), ImVec2(c.x + s * .12f, c.y - s * .55f), ImVec2(c.x + s * .12f, c.y + s * .55f), ImVec2(c.x - s * .25f, c.y + s * .2f)};
    d->AddConvexPolyFilled(horn, 5, col);
    d->AddRectFilled(ImVec2(c.x - s * .55f, c.y - s * .2f), ImVec2(c.x - s * .25f, c.y + s * .2f), col);
    if (muted) {
        const ImU32 red = IM_COL32(255, 96, 80, 255);
        d->AddLine(ImVec2(c.x + s * .3f, c.y - s * .3f), ImVec2(c.x + s * .72f, c.y + s * .3f), red, 3.f);
        d->AddLine(ImVec2(c.x + s * .72f, c.y - s * .3f), ImVec2(c.x + s * .3f, c.y + s * .3f), red, 3.f);
    } else {
        d->PathArcTo(ImVec2(c.x + s * .12f, c.y), s * .42f, -0.9f, 0.9f, 10);
        d->PathStroke(col, 0, 2.2f);
        d->PathArcTo(ImVec2(c.x + s * .12f, c.y), s * .72f, -0.9f, 0.9f, 12);
        d->PathStroke(col, 0, 2.2f);
    }
}

}  // namespace

void drawSoundAndHelpButtons(Game& g) {
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x;
    const float bw = 46.f, bh = 38.f, gap = 8.f, y = 10.f;
    const bool muted = g.soundMuted();
    const ImVec2 helpP(W - 14.f - bw, y), soundP(helpP.x - gap - bw, y);
    ImGui::SetNextWindowPos(ImVec2(soundP.x - 4.f, y - 4.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(2.f * bw + gap + 8.f, bh + 8.f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::Begin("##corner_buttons", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground);
    ImDrawList* d = ImGui::GetWindowDrawList();
    auto button = [&](const char* id, ImVec2 p, bool on) {
        ImGui::SetCursorScreenPos(p);
        const bool pressed = ImGui::InvisibleButton(id, ImVec2(bw, bh));
        const bool hover = ImGui::IsItemHovered();
        d->AddRectFilled(p, ImVec2(p.x + bw, p.y + bh), on ? IM_COL32(88, 34, 28, 235) : hover ? IM_COL32(86, 62, 28, 240) : IM_COL32(12, 14, 12, 215), 7.f);
        d->AddRect(p, ImVec2(p.x + bw, p.y + bh), on ? IM_COL32(255, 120, 96, 255) : IM_COL32(236, 231, 217, hover ? 255 : 170), 7.f, 0, hover ? 2.2f : 1.5f);
        return pressed;
    };
    if (button("##sound", soundP, muted)) g.toggleMute();
    drawSpeaker(d, ImVec2(soundP.x + bw * .5f, soundP.y + bh * .5f), 17.f, muted, kInk);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(muted ? "Sound is off. Click (or press K) to turn it on." : "Sound is on. Click (or press K) to mute everything.");
    if (button("##help", helpP, g.controlsOpen)) g.setControlsOpen(!g.controlsOpen);
    {
        const char* q = "?";
        const ImVec2 ts = ImGui::CalcTextSize(q);
        d->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.35f, ImVec2(helpP.x + (bw - ts.x * 1.35f) * .5f, helpP.y + (bh - ts.y * 1.35f) * .5f), kInk, q);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Controls and help (H or F1)");
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    if (muted) {   // a plain-words reminder next to the buttons, on every screen
        ImDrawList* bg = ImGui::GetForegroundDrawList();
        const char* msg = "SOUND OFF   (K)";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        const ImVec2 p(soundP.x - 12.f - ts.x, y + (bh - ts.y) * .5f);
        bg->AddRectFilled(ImVec2(p.x - 8.f, p.y - 3.f), ImVec2(p.x + ts.x + 8.f, p.y + ts.y + 3.f), IM_COL32(88, 34, 28, 225), 5.f);
        bg->AddText(p, IM_COL32(255, 226, 214, 255), msg);
    }
}

}  // namespace wl::game
