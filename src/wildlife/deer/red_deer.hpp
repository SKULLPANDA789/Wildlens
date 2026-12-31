// Red deer (stag, hind, calf) species-specific behaviour and perception tuning.
// Shared reaction logic lives in wildlife/shared/behaviour.{hpp,cpp} and perception.{hpp,cpp}.
#pragma once
#include <string>

#include "wildlife/shared/behaviour.hpp"

namespace wl::wildlife::species_def {

// Red deer (stag, hind, calf): wary herd animals. They raise their heads and watch for a long while, walk off stiffly if the
// intruder keeps coming, and only then break into a run, together. After a flight they stop, look back, and slowly go back to
// grazing.
inline BehaviourProfile makeRedDeer() {
    BehaviourProfile p;
    p.name = "red deer";
    p.style = ReactionStyle::WatchWalkRun;
    p.alertAt = .30f;
    p.withdrawAt = .46f;         // walks off early, while still only wary...
    p.fleeAt = .93f;             // ...and runs only when pushed
    p.calmBelow = .12f;
    p.fleeSeconds = 9.f;
    p.withdrawSpeed = 1.5f;
    p.withdrawGait = Gait::Walk;
    p.fleeAccel = 5.f;
    p.minDwell = 2.5f;
    p.alertHold = 4.f;
    p.recoverySeconds = 8.f;
    p.lookAtThreat = 1.f;
    p.herdAlarm = true;
    return p;
}

inline bool redDeerSense(const std::string& id, SenseProfile& out) {
    if (id == "RedDeerStag") { out = {84, 26, .06f, .35f}; return true; }
    if (id == "RedDeerHind") { out = {90, 28, .06f, .35f}; return true; }  // still the wariest animal in the reserve
    if (id == "RedDeerCalf") { out = {66, 21, .07f, .35f}; return true; }
    return false;
}

inline bool redDeerSenseBefore(const std::string& id, SenseProfile& out) {
    if (id == "RedDeerStag") { out = {125, 50, .05f, .35f}; return true; }
    if (id == "RedDeerHind") { out = {135, 55, .05f, .35f}; return true; }
    if (id == "RedDeerCalf") { out = {95, 38, .06f, .35f}; return true; }
    return false;
}

}  // namespace wl::wildlife::species_def
