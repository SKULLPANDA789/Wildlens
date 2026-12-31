// Bird species-specific behaviour and perception tuning (grey heron, mallard, ptarmigan).
// Shared reaction logic lives in wildlife/shared/behaviour.{hpp,cpp} and perception.{hpp,cpp}.
#pragma once
#include <string>

#include "wildlife/shared/behaviour.hpp"

namespace wl::wildlife::species_def {

// Grey heron: a patient, wary stalker. It stands tall and watches for a long while, wades quietly away through the shallows if
// the intruder keeps coming, and takes off (heavily, with a fixed flight path) only when pressed. After landing it stays on guard.
inline BehaviourProfile makeHeron() {
    BehaviourProfile p;
    p.name = "grey heron";
    p.style = ReactionStyle::WaderStalk;
    p.alertAt = .30f;
    p.withdrawAt = .50f;
    p.fleeAt = .88f;
    p.calmBelow = .12f;
    p.fleeSeconds = 40.f;        // a flight lasts until it has gone far enough, not until a short timer
    p.withdrawSpeed = .55f;
    p.withdrawGait = Gait::Walk;
    p.fleeSpeed = 9.f;           // flight speed (the live Fly state uses 9 m/s)
    p.escapeDistance = 110.f;
    p.minDwell = 3.f;
    p.alertHold = 5.f;
    p.recoverySeconds = 9.f;
    p.lookAtThreat = .8f;
    return p;
}

// Mallard: a flock. Wariness is shared, so the flock watches together; if the intruder keeps coming it swims off together, and
// if pressed it flushes together and lands together on the water further on.
inline BehaviourProfile makeMallard() {
    BehaviourProfile p;
    p.name = "mallard";
    p.style = ReactionStyle::FlockSwim;
    p.alertAt = .30f;
    p.withdrawAt = .45f;
    p.fleeAt = .85f;
    p.calmBelow = .12f;
    p.fleeSeconds = 40.f;
    p.withdrawSpeed = .75f;
    p.withdrawGait = Gait::Walk; // the Swim clip is played for ducks
    p.fleeSpeed = 9.f;
    p.escapeDistance = 120.f;
    p.minDwell = 2.5f;
    p.alertHold = 4.f;
    p.recoverySeconds = 10.f;
    p.lookAtThreat = .6f;
    p.flockAlarm = true;
    p.flockCoupling = .85f;
    return p;
}

// Ptarmigan: relies on camouflage. It freezes, creeps away if the intruder keeps coming, and bursts into flight only when very
// close ("sitting tight"), flying a short way before freezing again.
inline BehaviourProfile makePtarmigan() {
    BehaviourProfile p;
    p.name = "ptarmigan";
    p.style = ReactionStyle::SitTight;
    p.alertAt = .30f;
    p.withdrawAt = .45f;
    p.fleeAt = .80f;
    p.calmBelow = .12f;
    p.fleeSeconds = 40.f;
    p.withdrawSpeed = .45f;
    p.withdrawGait = Gait::Walk;
    p.fleeSpeed = 9.f;
    p.escapeDistance = 70.f;
    p.minDwell = 1.f;            // it creeps off only if the intruder pauses at the edge of its comfort; a steady walk goes straight to the burst
    p.alertHold = 8.f;
    p.recoverySeconds = 12.f;
    p.lookAtThreat = .3f;
    return p;
}

inline bool birdSense(const std::string& id, SenseProfile& out) {
    if (id == "Heron") { out = {52, 18, .07f, .4f}; return true; }
    if (id == "Mallard") { out = {48, 16.5f, .09f, .35f}; return true; }
    if (id == "Ptarmigan") { out = {20.5f, 6.8f, .11f, .4f}; return true; }
    return false;
}

inline bool birdSenseBefore(const std::string& id, SenseProfile& out) {
    if (id == "Heron") { out = {75, 30, .06f, .4f}; return true; }
    if (id == "Mallard") { out = {65, 26, .08f, .35f}; return true; }
    if (id == "Ptarmigan") { out = {26, 9, .1f, .4f}; return true; }
    return false;
}

}  // namespace wl::wildlife::species_def
