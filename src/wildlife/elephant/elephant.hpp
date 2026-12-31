// African elephant species-specific behaviour and perception tuning (introduced safari wildlife).
// Shared reaction logic lives in wildlife/shared/behaviour.{hpp,cpp} and perception.{hpp,cpp}.
#pragma once
#include <string>

#include "wildlife/shared/behaviour.hpp"

namespace wl::wildlife::species_def {

// African elephant: it has little to fear. It turns to face the intruder with its ears spread and watches for a long time; it
// moves off at an unhurried walk only when crowded, and breaks into its fast walk (an elephant cannot gallop) only if rushed
// at very close range.
inline BehaviourProfile makeElephant() {
    BehaviourProfile p;
    p.name = "african elephant";
    p.style = ReactionStyle::StandGround;
    p.alertAt = .34f;
    p.withdrawAt = .62f;
    p.fleeAt = .95f;
    p.calmBelow = .14f;
    p.fleeSeconds = 12.f;
    p.withdrawSpeed = 1.3f;
    p.withdrawGait = Gait::Walk;
    p.fleeSpeed = 5.2f;
    p.fleeAccel = 2.2f;          // a great weight to get moving
    p.escapeDistance = 45.f;     // it does not go far before it turns to look again
    p.fleeTurnRate = 1.1f;
    p.minDwell = 4.f;
    p.alertHold = 5.f;
    p.recoverySeconds = 7.f;
    p.lookAtThreat = .9f;
    p.herdAlarm = true;
    return p;
}

inline bool elephantSense(const std::string& id, SenseProfile& out) {
    if (id == "Elephant") { out = {52, 8, .08f, .45f}; return true; }  // notices you from afar, but is hard to trouble
    return false;
}

}  // namespace wl::wildlife::species_def
