#include "game/controls.hpp"

namespace wl::game {

const char* controlGroupName(ControlGroup g) {
    switch (g) {
        case ControlGroup::Movement: return "MOVEMENT";
        case ControlGroup::Camera: return "CAMERA";
        case ControlGroup::Focus: return "FOCUS";
        case ControlGroup::Exposure: return "EXPOSURE";
        case ControlGroup::Photography: return "PHOTOGRAPHY";
        case ControlGroup::Navigation: return "FINDING WILDLIFE";
        case ControlGroup::Interface: return "SOUND AND SCREENS";
    }
    return "";
}

const std::vector<ControlEntry>& controlEntries() {
    using G = ControlGroup;
    static const std::vector<ControlEntry> e = {
        {Action::MoveForward, G::Movement, "Walk forward"},
        {Action::MoveBack, G::Movement, "Walk backward"},
        {Action::MoveLeft, G::Movement, "Step left"},
        {Action::MoveRight, G::Movement, "Step right"},
        {Action::Sprint, G::Movement, "Sprint: hold together with the forward key (not while crouching or with the camera raised)"},
        {Action::Crouch, G::Movement, "Crouch: slower and quieter, a steadier camera"},
        {Action::RaiseCamera, G::Camera, "Raise or lower the camera (look through the viewfinder)", "Mouse: look around"},
        {Action::ZoomIn, G::Camera, "Zoom in (camera raised)", "Mouse wheel up"},
        {Action::ZoomOut, G::Camera, "Zoom out (camera raised)", "Mouse wheel down"},
        {Action::LensNext, G::Camera, "Change lens"},
        {Action::ShutterHalf, G::Focus, "Half-press: autofocus on the point under the frame"},
        {Action::AfMode, G::Focus, "Autofocus mode: single, continuous, manual"},
        {Action::AfPointCycle, G::Focus, "Move the autofocus point"},
        {Action::ManualFocusNear, G::Focus, "Manual focus: nearer"},
        {Action::ManualFocusFar, G::Focus, "Manual focus: farther"},
        {Action::ModeCycle, G::Exposure, "Exposure mode: manual, aperture priority, shutter priority"},
        {Action::ShutterFaster, G::Exposure, "Faster shutter"},
        {Action::ShutterSlower, G::Exposure, "Slower shutter"},
        {Action::ApertureWider, G::Exposure, "Wider aperture"},
        {Action::ApertureNarrower, G::Exposure, "Narrower aperture"},
        {Action::IsoUp, G::Exposure, "Higher ISO"},
        {Action::IsoDown, G::Exposure, "Lower ISO"},
        {Action::ExposureCompUp, G::Exposure, "Exposure compensation up"},
        {Action::ExposureCompDown, G::Exposure, "Exposure compensation down"},
        {Action::WbUp, G::Exposure, "White balance warmer"},
        {Action::WbDown, G::Exposure, "White balance cooler"},
        {Action::ToggleClipWarning, G::Exposure, "Show clipped highlights"},
        {Action::ShutterFull, G::Photography, "Take the photograph (camera raised)"},
        {Action::PhotoSize, G::Photography, "Photograph size: standard, high, 4K"},
        {Action::OpenReview, G::Photography, "Review your photographs"},
        {Action::OpenJournal, G::Photography, "Field journal"},
        {Action::OpenMap, G::Navigation, "Open or close the reserve map (click an animal or an objective to track it)"},
        {Action::TrackNext, G::Navigation, "Track the next objective, then off"},
        {Action::TrackNearest, G::Navigation, "Find the nearest animal: press again for the next nearest"},
        {Action::MinimapMode, G::Navigation, "Minimap: heading-up or north-up"},
        {Action::ToggleMute, G::Interface, "Mute or unmute all sound (also the speaker button, top right)"},
        {Action::ShowControls, G::Interface, "Show or hide this controls panel"},
        {Action::Pause, G::Interface, "Pause menu (closes the map and this panel first)"},
        {Action::ToggleDebug, G::Interface, "Performance overlay"},
        {Action::EndExpedition, G::Interface, "End the expedition and see the summary"},
    };
    return e;
}

std::string keyText(Action a) {
    const auto keys = keysFor(a);
    if (keys.empty()) return "(unbound)";
    std::string s;
    for (size_t i = 0; i < keys.size(); i++) s += (i ? " / " : "") + keys[i];
    return s;
}

bool hasControlEntry(Action a) {
    for (const auto& c : controlEntries()) if (c.action == a) return true;
    return false;
}

std::string fieldLegend() {
    return "WASD move   " + keyText(Action::Sprint) + "+W sprint   " + keyText(Action::Crouch) + " crouch   Right-click camera   " + keyText(Action::OpenMap) + " map   " + keyText(Action::TrackNext) +
           " track   " + keyText(Action::TrackNearest) + " nearest   " + keyText(Action::ToggleMute) + " sound   " + keyText(Action::ShowControls) + " controls   " + keyText(Action::Pause) + " pause";
}

}  // namespace wl::game
