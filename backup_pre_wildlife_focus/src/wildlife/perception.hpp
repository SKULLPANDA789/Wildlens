// Transparent disturbance model: a single 0..1 meter driven by distance, visibility, player noise and wind.
// This is simplified gameplay behaviour, not a claim about animal cognition.
#pragma once

namespace wl::wildlife {

struct SenseProfile {
    float noticeRadius;   // m: the player may be noticed inside this range while moving normally
    float fleeRadius;     // m: a standing, visible player this close is treated as a threat
    float settleRate;     // meter units per second recovered when nothing is wrong
    float sightFov;       // cos(half angle) of the visual field weighting (prey animals see wide)
    // Meter thresholds. The defaults are the original shared values; species behaviour profiles (behaviour.hpp) override them.
    float alertAt = .35f;      // Calm -> Alert above this
    float fleeAt = .85f;       // Alert -> Flee above this
    float calmBelow = .15f;    // Alert -> Calm below this
    float fleeSeconds = 9.f;   // how long a flight lasts at most
};

struct Stimulus {
    float distance = 1e9f;
    float playerSpeed = 0.f;       // m/s
    bool crouched = false;
    float viewCos = 1.f;           // dot(animal forward, direction to player)
    float windFromPlayer = 0.f;    // +1 = wind carries player scent straight to the animal, -1 = away
    bool lineOfSight = true;
};

enum class Awareness { Calm, Alert, Flee };

// Per-second rise of the meter for this stimulus.
float disturbanceRate(const SenseProfile& p, const Stimulus& s);

struct DisturbanceState {
    float level = 0.f;
    Awareness awareness = Awareness::Calm;
    float fleeTimer = 0.f;
};

// Advances the meter with hysteresis: Alert above .35, Flee above .85, back to Calm below .15 once the flee ended.
void stepDisturbance(DisturbanceState& d, const SenseProfile& p, const Stimulus& s, float dt);

}  // namespace wl::wildlife
