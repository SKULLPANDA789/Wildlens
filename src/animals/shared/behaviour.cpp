#include "wildlife/shared/behaviour.hpp"

#include <algorithm>

#include "wildlife/birds/birds.hpp"
#include "wildlife/deer/red_deer.hpp"
#include "wildlife/elephant/elephant.hpp"
#include "wildlife/other_species/fox_and_hare.hpp"
#include "wildlife/zebra/zebra.hpp"

namespace wl::wildlife {

namespace {

BehaviourProfile makeGeneric() { return BehaviourProfile{}; }

}  // namespace

float sharedAlarmLevel(float own, float loudestMate, float coupling) { return std::max(own, loudestMate * coupling); }

bool joinsFlush(const BrainState& self, const BrainState& mate) {
    return mate.mode == BrainMode::Fleeing && mate.timer < 1.5f && self.mode != BrainMode::Recovering && self.mode != BrainMode::Fleeing;
}

const BehaviourProfile& profileFor(const std::string& id) {
    static const BehaviourProfile generic = makeGeneric(),
                                  deer = species_def::makeRedDeer(),
                                  hare = species_def::makeHare(),
                                  fox = species_def::makeFox(),
                                  heron = species_def::makeHeron(),
                                  mallard = species_def::makeMallard(),
                                  ptarmigan = species_def::makePtarmigan(),
                                  elephant = species_def::makeElephant(),
                                  zebra = species_def::makeZebra();
    if (id == "RedDeerStag" || id == "RedDeerHind" || id == "RedDeerCalf") return deer;
    if (id == "MountainHare") return hare;
    if (id == "Fox") return fox;
    if (id == "Heron") return heron;
    if (id == "Mallard") return mallard;
    if (id == "Ptarmigan") return ptarmigan;
    if (id == "Elephant") return elephant;
    if (id == "Zebra") return zebra;
    return generic;
}

const std::vector<std::string>& allSpeciesIds() {
    static const std::vector<std::string> ids = {"RedDeerStag", "RedDeerHind", "RedDeerCalf", "Fox", "MountainHare", "Heron", "Mallard", "Ptarmigan", "Elephant", "Zebra"};
    return ids;
}

// {notice radius m, flee radius m, settle rate /s, visual field}. Gameplay tuning, informed by general field guidance; not
// measurements. The shared meter (perception.cpp) is unchanged: these numbers alone decide how close each species lets you come.
SenseProfile senseFor(const std::string& id) {
    SenseProfile out;
    if (species_def::redDeerSense(id, out)) return out;
    if (species_def::foxOrHareSense(id, out)) return out;
    if (species_def::birdSense(id, out)) return out;
    if (species_def::elephantSense(id, out)) return out;
    if (species_def::zebraSense(id, out)) return out;
    return {60, 20, .07f, .4f};
}

// The values up to the daylight build (2026-11-15). The safari species have no earlier values; they report their current ones.
SenseProfile senseBefore(const std::string& id) {
    SenseProfile out;
    if (species_def::redDeerSenseBefore(id, out)) return out;
    if (species_def::foxOrHareSenseBefore(id, out)) return out;
    if (species_def::birdSenseBefore(id, out)) return out;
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
