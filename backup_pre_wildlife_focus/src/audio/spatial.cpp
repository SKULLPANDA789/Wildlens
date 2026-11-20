#include "audio/spatial.hpp"

#include <algorithm>
#include <cmath>

namespace wl::audio {

float muteGainStep(float gain, bool muted, float dt) {
    const float step = dt / kMuteFadeSeconds;
    return muted ? std::max(0.f, gain - step) : std::min(1.f, gain + step);
}

float distanceGain(float distance, float maxDist, float refDist, float rolloff) {
    if (distance >= maxDist || maxDist <= refDist) return 0.f;
    const float d = std::max(distance, 0.f);
    float g = d <= refDist ? 1.f : refDist / (refDist + rolloff * (d - refDist));
    const float fadeStart = maxDist * .75f;
    if (d > fadeStart) {
        const float t = (d - fadeStart) / (maxDist - fadeStart);
        g *= .5f + .5f * std::cos(t * 3.14159265f);
    }
    return std::clamp(g, 0.f, 1.f);
}

float panFor(glm::vec3 listener, float yaw, glm::vec3 source) {
    glm::vec2 to(source.x - listener.x, source.z - listener.z);
    const float d = glm::length(to);
    if (d < 1e-3f) return 0.f;
    to /= d;
    const glm::vec2 right(-std::cos(yaw), std::sin(yaw));   // the listener's right-hand side in the ground plane
    const float side = std::clamp(glm::dot(to, right), -1.f, 1.f);
    return side * std::min(1.f, d / 2.5f);
}

void panGains(float pan, float& left, float& right) {
    const float a = (std::clamp(pan, -1.f, 1.f) * .5f + .5f) * 1.57079633f;   // 0 = left, pi/2 = right
    left = std::cos(a);
    right = std::sin(a);
}

float airLowpassCoef(float distance, float occlusion, float sampleRate) {
    // The cut-off falls from 16 kHz close by to about 2.5 kHz at 400 m, and blocked terrain takes a further share of it.
    float fc = 16000.f / (1.f + distance / 65.f);
    fc *= 1.f - .65f * std::clamp(occlusion, 0.f, 1.f);
    fc = std::clamp(fc, 700.f, 16000.f);
    return std::clamp(1.f - std::exp(-6.2831853f * fc / sampleRate), 0.f, 1.f);
}

float occlusionGain(float occlusion, float blockedGain) { return 1.f - (1.f - blockedGain) * std::clamp(occlusion, 0.f, 1.f); }

float dbToGain(float db) { return std::pow(10.f, db / 20.f); }
float semitonesToRate(float semitones) { return std::pow(2.f, semitones / 12.f); }

}  // namespace wl::audio
