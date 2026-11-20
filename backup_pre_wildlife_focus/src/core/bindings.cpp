#include "core/bindings.hpp"

namespace wl {

const std::vector<Binding>& bindings() {
    using namespace key;
    static const std::vector<Binding> b = {
        {Action::MoveForward, W, false}, {Action::MoveBack, S, false},
        {Action::MoveLeft, A, false}, {Action::MoveRight, D, false},
        {Action::Sprint, LeftShift, false}, {Action::Crouch, LeftControl, false},
        {Action::Crouch, C, false},
        {Action::RaiseCamera, MouseRight, true}, {Action::ShutterHalf, F, false},
        {Action::ShutterFull, MouseLeft, true},
        {Action::LensNext, L, false}, {Action::ZoomIn, E, false}, {Action::ZoomOut, Q, false},
        {Action::ShutterFaster, Up, false}, {Action::ShutterSlower, Down, false},
        {Action::ApertureNarrower, Right, false}, {Action::ApertureWider, Left, false},
        {Action::IsoUp, PageUp, false}, {Action::IsoDown, PageDown, false},
        {Action::ExposureCompUp, Equal, false}, {Action::ExposureCompDown, Minus, false},
        {Action::WbUp, RightBracket, false}, {Action::WbDown, LeftBracket, false},
        // M is the map now, so exposure mode (M/A/S) moved to X.
        {Action::ModeCycle, X, false}, {Action::AfMode, V, false}, {Action::AfPointCycle, B, false},
        {Action::ManualFocusNear, Comma, false}, {Action::ManualFocusFar, Period, false},
        {Action::ToggleClipWarning, Z, false}, {Action::OpenReview, Tab, false}, {Action::OpenJournal, J, false},
        {Action::Pause, Escape, false}, {Action::ToggleDebug, F3, false}, {Action::EndExpedition, F10, false},
        {Action::OpenMap, M, false}, {Action::TrackNext, T, false}, {Action::MinimapMode, N, false},
        {Action::PhotoSize, R, false},
        // Safari sprint: sound, the controls panel, and "find the nearest animal"
        {Action::ToggleMute, K, false},
        {Action::ShowControls, H, false}, {Action::ShowControls, F1, false},
        {Action::TrackNearest, G, false},
    };
    return b;
}

std::string keyLabel(int k, bool mouse) {
    if (mouse) return k == key::MouseLeft ? "Left mouse button" : k == key::MouseRight ? "Right mouse button" : "Mouse button " + std::to_string(k);
    if (k >= 'A' && k <= 'Z') return std::string(1, char(k));
    switch (k) {
        case key::Comma: return ",";
        case key::Minus: return "-";
        case key::Period: return ".";
        case key::Equal: return "=";
        case key::LeftBracket: return "[";
        case key::RightBracket: return "]";
        case key::Escape: return "Esc";
        case key::Tab: return "Tab";
        case key::Right: return "Right arrow";
        case key::Left: return "Left arrow";
        case key::Down: return "Down arrow";
        case key::Up: return "Up arrow";
        case key::PageUp: return "Page Up";
        case key::PageDown: return "Page Down";
        case key::F1: return "F1";
        case key::F3: return "F3";
        case key::F10: return "F10";
        case key::LeftShift: return "Shift";
        case key::LeftControl: return "Ctrl";
    }
    return "Key " + std::to_string(k);
}

std::vector<std::string> keysFor(Action a) {
    std::vector<std::string> out;
    for (const Binding& b : bindings()) if (b.action == a) out.push_back(keyLabel(b.key, b.mouse));
    return out;
}

}  // namespace wl
