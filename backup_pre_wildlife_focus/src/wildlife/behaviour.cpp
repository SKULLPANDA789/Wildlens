#include "wildlife/behaviour.hpp"

#include <algorithm>

namespace wl::wildlife {

namespace {

BehaviourProfile makeGeneric() { return BehaviourProfile{}; }

// Red deer (stag, hind, calf): wary herd animals. They raise their heads and watch for a long while, walk off stiffly if the
// intruder keeps coming, and only then break into a run, together. After a flight they stop, look back, and slowly go back to
// grazing.
BehaviourProfile makeRedDeer() {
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

// Mountain hare: a small animal that relies on stillness. It freezes, head low, until the intruder is very close, then bursts
// away at once in a zigzag, runs a short way (about 60 m), and freezes again for a long time.
BehaviourProfile makeHare() {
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
BehaviourProfile makeFox() {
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

// Grey heron: a patient, wary stalker. It stands tall and watches for a long while, wades quietly away through the shallows if
// the intruder keeps coming, and takes off (heavily, with a fixed flight path) only when pressed. After landing it stays on guard.
BehaviourProfile makeHeron() {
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
BehaviourProfile makeMallard() {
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
BehaviourProfile makePtarmigan() {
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

// --- safari wildlife (introduced; tuned like the others from general descriptions of how each reacts to a person on foot) ---

// African elephant: it has little to fear. It turns to face the intruder with its ears spread and watches for a long time; it
// moves off at an unhurried walk only when crowded, and breaks into its fast walk (an elephant cannot gallop) only if rushed
// at very close range.
BehaviourProfile makeElephant() {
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

// Lion: an apex predator at rest. It lifts its head and stares, in no hurry; it walks away when the intruder is close enough
// to be a nuisance, and runs only if it is rushed.
BehaviourProfile makeLion() {
    BehaviourProfile p;
    p.name = "lion";
    p.style = ReactionStyle::Confident;
    p.alertAt = .32f;
    p.withdrawAt = .58f;
    p.fleeAt = .94f;
    p.calmBelow = .12f;
    p.fleeSeconds = 10.f;
    p.withdrawSpeed = 1.5f;
    p.withdrawGait = Gait::Walk;
    p.fleeSpeed = 10.f;
    p.fleeAccel = 7.f;
    p.escapeDistance = 70.f;
    p.fleeTurnRate = 2.6f;
    p.minDwell = 3.5f;
    p.alertHold = 5.f;
    p.recoverySeconds = 6.f;
    p.lookAtThreat = 1.f;
    return p;
}

// Plains zebra: a herd animal of open ground, watchful but far less shy than deer. The herd raises its heads together, drifts
// away at a walk if followed, then bolts together at a gallop, runs a hundred metres or so, wheels and looks back.
BehaviourProfile makeZebra() {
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

}  // namespace

float sharedAlarmLevel(float own, float loudestMate, float coupling) { return std::max(own, loudestMate * coupling); }

bool joinsFlush(const BrainState& self, const BrainState& mate) {
    return mate.mode == BrainMode::Fleeing && mate.timer < 1.5f && self.mode != BrainMode::Recovering && self.mode != BrainMode::Fleeing;
}

const BehaviourProfile& profileFor(const std::string& id) {
    static const BehaviourProfile generic = makeGeneric(), deer = makeRedDeer(), hare = makeHare(), fox = makeFox(), heron = makeHeron(), mallard = makeMallard(), ptarmigan = makePtarmigan(),
                                  elephant = makeElephant(), lion = makeLion(), zebra = makeZebra();
    if (id == "RedDeerStag" || id == "RedDeerHind" || id == "RedDeerCalf") return deer;
    if (id == "MountainHare") return hare;
    if (id == "Fox") return fox;
    if (id == "Heron") return heron;
    if (id == "Mallard") return mallard;
    if (id == "Ptarmigan") return ptarmigan;
    if (id == "Elephant") return elephant;
    if (id == "Lion") return lion;
    if (id == "Zebra") return zebra;
    return generic;
}

const std::vector<std::string>& allSpeciesIds() {
    static const std::vector<std::string> ids = {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Fox", "MountainHare", "Heron", "Mallard", "Ptarmigan", "Elephant", "Lion", "Zebra"};
    return ids;
}

// {notice radius m, flee radius m, settle rate /s, visual field}. Gameplay tuning, informed by general field guidance; not
// measurements. The shared meter (perception.cpp) is unchanged: these numbers alone decide how close each species lets you come.
SenseProfile senseFor(const std::string& id) {
    if (id == "RedDeerStag") return {84, 26, .06f, .35f};
    if (id == "RedDeerHind") return {90, 28, .06f, .35f};       // still the wariest animal in the reserve
    if (id == "RedDeerCalf") return {66, 21, .07f, .35f};
    if (id == "Fox") return {51, 16, .08f, .5f};
    if (id == "MountainHare") return {29, 9.5f, .09f, .25f};
    if (id == "Heron") return {52, 18, .07f, .4f};
    if (id == "Mallard") return {48, 16.5f, .09f, .35f};
    if (id == "Ptarmigan") return {20.5f, 6.8f, .11f, .4f};
    if (id == "Elephant") return {52, 8, .08f, .45f};           // notices you from afar, but is hard to trouble
    if (id == "Lion") return {48, 8, .08f, .5f};
    if (id == "Zebra") return {74, 21, .07f, .3f};
    return {60, 20, .07f, .4f};
}

// The values up to the daylight build (2026-11-15). The safari species have no earlier values; they report their current ones.
SenseProfile senseBefore(const std::string& id) {
    if (id == "RedDeerStag") return {125, 50, .05f, .35f};
    if (id == "RedDeerHind") return {135, 55, .05f, .35f};
    if (id == "RedDeerCalf") return {95, 38, .06f, .35f};
    if (id == "Fox") return {70, 26, .07f, .5f};
    if (id == "MountainHare") return {38, 14, .08f, .25f};
    if (id == "Heron") return {75, 30, .06f, .4f};
    if (id == "Mallard") return {65, 26, .08f, .35f};
    if (id == "Ptarmigan") return {26, 9, .1f, .4f};
    return senseFor(id);
}

SenseProfile applyProfile(SenseProfile s, const BehaviourProfile& p) {
    s.alertAt = p.alertAt;
    s.fleeAt = p.fleeAt;
    s.calmBelow = p.calmBelow;
    s.fleeSeconds = p.fleeSeconds;
    return s;
}

const char* brainModeLabel(BrainMode m) {
    switch (m) {
        case BrainMode::Calm: return "calm";
        case BrainMode::Watching: return "watching";
        case BrainMode::Withdrawing: return "withdrawing";
        case BrainMode::Fleeing: return "fleeing";
        case BrainMode::Recovering: return "recovering";
    }
    return "";
}

BrainOutput brainStep(BrainState& s, const BehaviourProfile& p, const BrainInput& in) {
    BrainOutput o;
    const BrainMode prev = s.mode;
    s.timer += in.dt;
    auto go = [&](BrainMode m) { if (s.mode != m) { s.mode = m; s.timer = 0.f; } };
    const bool flee = in.awareness == Awareness::Flee, alert = in.awareness == Awareness::Alert;
    switch (s.mode) {
        case BrainMode::Calm:
            if (flee) go(BrainMode::Fleeing);
            else if (alert) go(BrainMode::Watching);
            break;
        case BrainMode::Watching:
            if (flee) go(BrainMode::Fleeing);
            else if (p.withdrawAt <= 1.f && in.level >= p.withdrawAt && s.timer >= p.minDwell) go(BrainMode::Withdrawing);
            else if (in.awareness == Awareness::Calm && s.timer >= p.alertHold) go(BrainMode::Calm);
            break;
        case BrainMode::Withdrawing:
            if (flee) go(BrainMode::Fleeing);
            else if (in.level < p.withdrawAt - .08f && s.timer >= p.minDwell) go(BrainMode::Watching);   // hysteresis and a minimum dwell: no flicker at the threshold
            break;
        case BrainMode::Fleeing:
            if (!flee || (p.escapeDistance > 0.f && in.fleeRun >= p.escapeDistance)) go(BrainMode::Recovering);
            break;
        case BrainMode::Recovering:
            if (flee) go(BrainMode::Fleeing);
            else if (s.timer >= p.recoverySeconds) go(alert ? BrainMode::Watching : BrainMode::Calm);
            break;
    }
    (void)alert;
    switch (s.mode) {
        case BrainMode::Calm: break;
        case BrainMode::Watching: case BrainMode::Recovering: o.lookWeight = p.lookAtThreat; break;
        case BrainMode::Withdrawing: o.gait = p.withdrawGait; o.speed = p.withdrawSpeed; o.lookWeight = p.lookAtThreat * .6f; break;
        case BrainMode::Fleeing: o.gait = Gait::Run; o.speed = p.fleeSpeed; break;
    }
    o.mode = s.mode;
    o.flightStarted = s.mode == BrainMode::Fleeing && prev != BrainMode::Fleeing;
    o.flightEndedEarly = prev == BrainMode::Fleeing && s.mode == BrainMode::Recovering && flee;
    o.relaxed = prev != BrainMode::Calm && s.mode == BrainMode::Calm;
    return o;
}

}  // namespace wl::wildlife
