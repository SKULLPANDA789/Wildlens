// How fast the photographer moves, and how the step cadence and the view bob follow from it. Pure constants and functions
// (no GL, no input), so the unit tests check the same numbers the game uses.
//
// Safari sprint (2026-11-16): walking went from 1.75 to 2.5 m/s (a brisk walk) and Shift + W from 4.4 to 6.5 m/s (a run),
// so the 2 km reserve can be crossed in about five minutes instead of eight. Crouching and walking with the camera raised
// are unchanged: they are the stealth gaits and the wildlife tuning depends on them.
#pragma once
#include <algorithm>

namespace wl::game::gait {

inline constexpr float kWalkBefore = 1.75f, kSprintBefore = 4.4f;   // the speeds up to the daylight build, kept for the tests
inline constexpr float kWalk = 2.5f;      // m/s, W
inline constexpr float kSprint = 6.5f;    // m/s, Shift + W
inline constexpr float kCrouch = .85f;    // m/s, Ctrl or C held
inline constexpr float kRaised = 1.05f;   // m/s, camera at the eye
inline constexpr float kAccel = 8.f;      // 1/s: the velocity closes this fraction of the gap to the wished velocity per second
inline constexpr float kMaxStepM = .30f;  // longest single collision step; faster movement is split into several

// Crouching and the raised camera outrank the sprint key: you cannot run bent double or with the camera at your eye.
inline float maxSpeed(bool crouched, bool cameraRaised, bool sprintHeld) { return crouched ? kCrouch : cameraRaised ? kRaised : sprintHeld ? kSprint : kWalk; }

// The speed the wildlife's noise model is given for a player moving at `speed`. The shared disturbance meter (wildlife/perception.cpp)
// scales the noticing radius with the player's speed; walking and running got faster, but a person walking briskly is not
// proportionally louder, so the same gait is heard as before: stealth speeds are heard as they are, a walk as 1.75 m/s, a run as
// 4.4 m/s, with straight lines between. (The photographer comes closer before an animal reacts through the per-species radii in
// senseFor(), not through a quieter walk or run.)
inline float perceivedSpeed(float speed) {
    auto seg = [](float v, float a0, float a1, float b0, float b1) { return b0 + (b1 - b0) * (v - a0) / (a1 - a0); };
    if (speed <= kRaised) return speed;
    if (speed <= kWalk) return seg(speed, kRaised, kWalk, kRaised, kWalkBefore);
    if (speed <= kSprint) return seg(speed, kWalk, kSprint, kWalkBefore, kSprintBefore);
    return kSprintBefore + (speed - kSprint) * .5f;
}

// 0 at walking pace or below, 1 flat out.
inline float sprintFraction(float speed) { return std::clamp((speed - kWalk) / (kSprint - kWalk), 0.f, 1.f); }

// Metres per footstep. Walking 1.35 m (about 1.9 steps a second at 2.5 m/s), opening up to 2.3 m at a run (about 2.8 steps a
// second): the cadence of a person, not of a faster film.
inline float stride(bool crouched, float speed) { return crouched ? .55f : 1.35f + (2.3f - 1.35f) * sprintFraction(speed); }

// Vertical view bob in metres: barely there at a walk, a little more at a run.
inline float bobAmplitude(float speed) { return .012f * std::min(1.f, speed) * (1.f + .5f * sprintFraction(speed)); }

// How many collision sub-steps a frame's movement needs so that no single step is longer than kMaxStepM.
inline int subSteps(float distance) { return std::clamp(int(distance / kMaxStepM) + 1, 1, 8); }

}  // namespace wl::game::gait
