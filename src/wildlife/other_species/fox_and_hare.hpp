// Red fox and mountain hare species-specific behaviour and perception tuning.
// Shared reaction logic lives in wildlife/shared/behaviour.{hpp,cpp} and perception.{hpp,cpp}.
#pragma once
#include <string>

#include "wildlife/shared/behaviour.hpp"

namespace wl::wildlife::species_def {

// Mountain hare: a small animal that relies on stillness. It freezes, head low, until the intruder is very close, then bursts
// away at once in a zigzag, runs a short way (about 60 m), and freezes again for a long time.
inline BehaviourProfile makeHare() {
    BehaviourProfile p;
    p.name = "mountain hare";
    p.style = ReactionStyle::FreezeBolt;
    p.alertAt = .30f;
    p.withdrawAt = 9.f;          // never walks away: freeze or bolt
    p.fleeAt = .70f;
    p.calmBelow = .12f;
    p.fleeSeconds = 9.f;
    p.fleeSpeed = 9.f;
    p.fleeAccel = 18.f;          // near-instant burst
    p.escapeDistance = 60.f;
    p.zigzagAmp = .55f;
    p.zigzagHz = 1.3f;
    p.fleeTurnRate = 5.f;        // a hare can swerve sharply at speed
    p.alertHold = 6.f;
    p.recoverySeconds = 14.f;
    p.lookAtThreat = .35f;
    // The Run clip's foot speed measures 0.00 (two hind feet moving together defeat the stance-foot detector). A bound of about
    // 1.2 m in the clip's 0.20 s cycle gives 6 m/s; the playback rate is matched to that.
    p.runClipSpeed = 6.f;
    return p;
}

// Fox: a self-reliant forager. It stops to study the intruder, withdraws at a trot while keeping an eye on it, and only runs
// if pressed hard.
inline BehaviourProfile makeFox() {
    BehaviourProfile p;
    p.name = "red fox";
    p.style = ReactionStyle::ObserveWithdraw;
    p.alertAt = .28f;
    p.withdrawAt = .50f;
    p.fleeAt = .90f;
    p.calmBelow = .12f;
    p.fleeSeconds = 9.f;
    p.withdrawSpeed = 2.4f;
    p.withdrawGait = Gait::Trot;
    p.fleeAccel = 9.f;
    p.escapeDistance = 90.f;
    p.fleeTurnRate = 3.2f;
    p.minDwell = 3.5f;           // stops to look back, trots on, stops again: deliberate, not twitchy
    p.alertHold = 3.f;
    p.recoverySeconds = 5.f;
    p.lookAtThreat = .7f;
    return p;
}

inline bool foxOrHareSense(const std::string& id, SenseProfile& out) {
    if (id == "Fox") { out = {51, 16, .08f, .5f}; return true; }
    if (id == "MountainHare") { out = {29, 9.5f, .09f, .25f}; return true; }
    return false;
}

inline bool foxOrHareSenseBefore(const std::string& id, SenseProfile& out) {
    if (id == "Fox") { out = {70, 26, .07f, .5f}; return true; }
    if (id == "MountainHare") { out = {38, 14, .08f, .25f}; return true; }
    return false;
}

}  // namespace wl::wildlife::species_def
