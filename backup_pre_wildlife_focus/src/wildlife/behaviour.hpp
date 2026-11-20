// Species behaviour profiles and the pure decision component ("Brain") that turns the disturbance meter into a reaction.
// No GL, no assets, no world: the whole reaction logic is unit-tested without a window (tests/tests.cpp).
//
// The shared perception model (perception.hpp) still produces one 0..1 disturbance meter from distance, player speed, scent,
// visibility and view angle. What differs by species is what the animal DOES as that meter rises and falls: this module.
// Sprint 2 covers the red deer, the mountain hare and the fox. Every other species uses ReactionStyle::Generic, which the
// existing code path in wildlife.cpp handles unchanged.
//
// These are gameplay tunings informed by general natural-history descriptions of each animal's typical response to a human
// on foot. They have not been checked against field studies, and the in-game notes keep the disclaimer that behaviour is a
// simplified approximation.
#pragma once
#include <string>
#include <vector>

#include "wildlife/perception.hpp"

namespace wl::wildlife {

enum class ReactionStyle {
    Generic,          // existing shared behaviour
    WatchWalkRun,     // red deer: raise the head and watch, walk off if pushed, run if pressed, stop and look back
    FreezeBolt,       // mountain hare: freeze, then burst away in a zigzag, run a short way, freeze again
    ObserveWithdraw,  // fox: stop and study the intruder, withdraw at a trot keeping its distance, run only if pressed hard
    WaderStalk,       // heron: stand tall and watch, wade quietly away through the shallows, take off only if pressed, land further on
    FlockSwim,        // mallard: the flock watches together, swims off together, flushes together, settles together
    SitTight,         // ptarmigan: freeze on the ground, creep away, burst into flight only when almost trodden on, freeze again
    // Safari wildlife (introduced, not native to the Highlands):
    StandGround,      // elephant: turns to face the intruder, ears out, and holds its ground; ambles off only when crowded
    Confident,        // lion: watches without getting up a hurry, walks away when it has had enough, runs only if rushed
    HerdBolt,         // plains zebra: the herd watches together, drifts off at a walk, then bolts together and wheels to look back
};

enum class BrainMode { Calm, Watching, Withdrawing, Fleeing, Recovering };
enum class Gait { Stand, Walk, Trot, Run };

struct BehaviourProfile {
    const char* name = "generic";
    ReactionStyle style = ReactionStyle::Generic;
    // Disturbance-meter thresholds (copied into the species' SenseProfile).
    float alertAt = .35f;        // start watching
    float withdrawAt = 9.f;      // start moving away at a walk or trot; above 1 means this species never withdraws
    float fleeAt = .85f;         // break into a run
    float calmBelow = .15f;      // relax
    float fleeSeconds = 9.f;     // longest flight
    // Movement.
    float withdrawSpeed = 0.f;   // m/s while withdrawing
    Gait withdrawGait = Gait::Walk;
    float fleeSpeed = 0.f;       // m/s; 0 = the species' own run speed
    float fleeAccel = 6.f;       // m/s2: how quickly it reaches that speed
    float escapeDistance = 0.f;  // m run from where the flight began before it stops (0 = run until the flight timer ends)
    float zigzagAmp = 0.f;       // radians of swerve while running (hare)
    float zigzagHz = 0.f;
    float fleeTurnRate = 0.f;    // rad/s while running (0 = the shared default, which suits large animals)
    // Timing and posture.
    float minDwell = 1.5f;       // s in Watching or Withdrawing before it may switch between them (stops flicker)
    float alertHold = 2.f;       // s watching before it may relax
    float recoverySeconds = 3.f; // s on guard after a flight before going back to normal
    float lookAtThreat = 1.f;    // 0..1 how much it turns its head to the intruder while wary
    // Animation: the Run clip's foot speed when the measured value is unusable (0 = use the measurement).
    float runClipSpeed = 0.f;
    bool herdAlarm = false;      // a flight spreads to herd mates
    bool flockAlarm = false;     // flock birds share alarm both ways: any member's rising wariness and any member's take-off spread to all
    float flockCoupling = .85f;  // a flock mate's disturbance level counts for this fraction of its value
};

// A flock member's disturbance level once the flock's alarm is counted: its own, or the loudest mate's scaled by the coupling.
float sharedAlarmLevel(float own, float loudestMate, float coupling);

struct BrainState;
// True if a bird in state `self` is taken up into the flush of a mate in state `mate`: the mate took off within the last 1.5 s, and
// this bird is not itself in flight or recovering from one (so a flock does not keep lifting off again as its members land).
bool joinsFlush(const BrainState& self, const BrainState& mate);

// The profile for a species id ("RedDeerStag", "MountainHare", "Fox", ...). Unknown species get the Generic profile.
const BehaviourProfile& profileFor(const std::string& speciesId);
// How far each species senses the photographer: notice radius, flee radius, settle rate and visual field (perception.hpp).
// One table for the game and the tests. Safari sprint (2026-11-16): every radius was shortened, species by species, so the
// photographer can come much closer before an animal becomes wary; `senseBefore` keeps the earlier values for comparison.
SenseProfile senseFor(const std::string& speciesId);
SenseProfile senseBefore(const std::string& speciesId);
// Every species id the game loads, in load order (the eight Highland species, then elephant, lion, zebra).
const std::vector<std::string>& allSpeciesIds();
// A sense profile with this behaviour profile's meter thresholds. Used by the game and by the tests, so they cannot differ.
SenseProfile applyProfile(SenseProfile sense, const BehaviourProfile& p);

struct BrainState {
    BrainMode mode = BrainMode::Calm;
    float timer = 0.f;           // seconds in the current mode
};

struct BrainInput {
    Awareness awareness = Awareness::Calm;   // from the disturbance meter, with this species' thresholds
    float level = 0.f;                       // the meter, 0..1
    float fleeRun = 0.f;                     // metres moved since the flight began
    float dt = 1.f / 30.f;
};

struct BrainOutput {
    BrainMode mode = BrainMode::Calm;
    Gait gait = Gait::Stand;
    float speed = 0.f;                       // m/s the animal should be moving away at (0 when watching)
    float lookWeight = 0.f;                  // head-turn toward the intruder
    bool flightStarted = false;              // entered Fleeing this step
    bool flightEndedEarly = false;           // stopped running because it had gone far enough, while the meter still said flee
    bool relaxed = false;                    // returned to Calm this step
};

// One fixed step. Deterministic: depends only on its arguments and the state.
BrainOutput brainStep(BrainState& s, const BehaviourProfile& p, const BrainInput& in);

const char* brainModeLabel(BrainMode m);

}  // namespace wl::wildlife
