// The live input bindings: which key or mouse button triggers which named Action. One table, used by the input code (platform.cpp),
// the Controls panel and the tests. Pure data: the key numbers are GLFW's (platform.cpp static_asserts every one of them).
#pragma once
#include <string>
#include <vector>

#include "core/platform.hpp"

namespace wl {

struct Binding { Action action; int key; bool mouse; };

const std::vector<Binding>& bindings();

// "W", "Left Shift", "Page Up", "Right mouse button" ...
std::string keyLabel(int key, bool mouse);

// The labels of every key bound to `a`, in table order.
std::vector<std::string> keysFor(Action a);

namespace key {   // GLFW key codes (core/platform.cpp checks these against GLFW's own macros)
inline constexpr int Comma = 44, Minus = 45, Period = 46, Equal = 61, A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72, J = 74, K = 75, L = 76, M = 77, N = 78, Q = 81, R = 82, S = 83,
                     T = 84, V = 86, W = 87, X = 88, Z = 90, LeftBracket = 91, RightBracket = 93, Escape = 256, Tab = 258, Right = 262, Left = 263, Down = 264, Up = 265, PageUp = 266, PageDown = 267,
                     F1 = 290, F3 = 292, F10 = 299, LeftShift = 340, LeftControl = 341;
inline constexpr int MouseLeft = 0, MouseRight = 1;
}  // namespace key

}  // namespace wl
