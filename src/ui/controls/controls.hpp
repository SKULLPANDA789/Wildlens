// What every key and mouse button does, in one table: the Controls panel draws it, the tests check it, and the input mapping in
// core/bindings.cpp is the other half (the panel reads the live bindings from there, so it can never show a key that is not bound).
// Pure data and logic: no GL, no GLFW.
#pragma once
#include <string>
#include <vector>

#include "core/bindings.hpp"
#include "core/platform.hpp"

namespace wl::game {

enum class ControlGroup { Movement, Camera, Focus, Exposure, Photography, Navigation, Interface };
const char* controlGroupName(ControlGroup g);

struct ControlEntry {
    Action action;            // the named action; its keys come from the live binding table
    ControlGroup group;
    const char* what;         // what it does, in the words the panel shows
    const char* also = "";    // another way of doing the same thing that is not a key binding ("Mouse wheel", ...)
};

// Every Action appears at least once. Order is the order of the panel.
const std::vector<ControlEntry>& controlEntries();

// "Shift", "Ctrl / C", "H / F1": the keys bound to the action, joined; "(unbound)" if there are none.
std::string keyText(Action a);

bool hasControlEntry(Action a);

// The one-line key legend at the foot of the field view, built from the same bindings so it cannot drift from them.
std::string fieldLegend();

}  // namespace wl::game
