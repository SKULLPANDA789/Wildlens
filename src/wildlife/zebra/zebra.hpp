// Plains zebra species-specific behaviour and perception tuning (introduced safari wildlife).
// Shared reaction logic lives in wildlife/shared/behaviour.{hpp,cpp} and perception.{hpp,cpp}.
#pragma once
#include <string>

#include "wildlife/shared/behaviour.hpp"

namespace wl::wildlife::species_def {

// Plains zebra: a herd animal of open ground, watchful but far less shy than deer. The herd raises its heads together, drifts
// away at a walk if followed, then bolts together at a gallop, runs a hundred metres or so, wheels and looks back.
inline BehaviourProfile makeZebra() {
    BehaviourProfile p;
    p.name = "plains zebra";
    p.style = ReactionStyle::HerdBolt;
    p.alertAt = .30f;
    p.withdrawAt = .50f;
    p.fleeAt = .90f;
    p.calmBelow = .12f;
    p.fleeSeconds = 12.f;
    p.withdrawSpeed = 1.5f;
    p.withdrawGait = Gait::Walk;
    p.fleeSpeed = 11.f;
    p.fleeAccel = 6.f;
    p.escapeDistance = 110.f;
    p.fleeTurnRate = 2.2f;
    p.minDwell = 2.5f;
    p.alertHold = 4.f;
    p.recoverySeconds = 7.f;
    p.lookAtThreat = 1.f;
    p.herdAlarm = true;
    return p;
}

inline bool zebraSense(const std::string& id, SenseProfile& out) {
    if (id == "Zebra") { out = {74, 21, .07f, .3f}; return true; }
    return false;
}

}  // namespace wl::wildlife::species_def
