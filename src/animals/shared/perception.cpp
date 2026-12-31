#include "wildlife/shared/perception.hpp"

#include <algorithm>
#include <cmath>

namespace wl::wildlife {

float disturbanceRate(const SenseProfile& p, const Stimulus& s) {
    float radius = p.noticeRadius;
    radius *= s.crouched ? 0.6f : 1.f;
    // Noise: running is far louder than walking; holding still barely registers at range.
    float noise = std::clamp(s.playerSpeed / 3.2f, 0.f, 1.5f);
    radius *= 0.55f + 0.45f * noise;
    // Scent carries downwind: up to +45% range when upwind of the animal, -25% when downwind.
    radius *= 1.f + (s.windFromPlayer > 0 ? 0.45f * s.windFromPlayer : 0.25f * s.windFromPlayer);
    if (!s.lineOfSight) radius *= 0.6f;
    radius *= 0.8f + 0.2f * std::clamp((s.viewCos + 1.f) * .5f / std::max(p.sightFov, .01f), 0.f, 1.f);
    if (s.distance >= radius) return 0.f;
    float t = 1.f - s.distance / radius;  // 0 at the edge, 1 at the animal
    float rate = 0.35f * t * t + 0.1f * t;
    // Inside flee radius a visible player raises the meter quickly, more so when moving.
    if (s.distance < p.fleeRadius && s.lineOfSight) rate += (1.f + 1.6f * std::min(noise, 1.f)) * 0.4f * (1.f - s.distance / p.fleeRadius);
    return rate;
}

void stepDisturbance(DisturbanceState& d, const SenseProfile& p, const Stimulus& s, float dt) {
    float rise = disturbanceRate(p, s);
    d.level += (rise > 0 ? rise : -p.settleRate) * dt;
    d.level = std::clamp(d.level, 0.f, 1.f);
    switch (d.awareness) {
        case Awareness::Calm:
            if (d.level > p.alertAt) d.awareness = Awareness::Alert;
            break;
        case Awareness::Alert:
            if (d.level > p.fleeAt) { d.awareness = Awareness::Flee; d.fleeTimer = p.fleeSeconds; }
            else if (d.level < p.calmBelow) d.awareness = Awareness::Calm;
            break;
        case Awareness::Flee:
            d.fleeTimer -= dt;
            if (d.fleeTimer <= 0.f) d.awareness = d.level > p.alertAt ? Awareness::Alert : Awareness::Calm;
            break;
    }
}

}  // namespace wl::wildlife
