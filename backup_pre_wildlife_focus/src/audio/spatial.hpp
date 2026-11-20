// Pure audio maths (no device, no GL): how loud and from where a sound reaches the photographer, the mute fade, pitch and loudness
// conversions. The mixer in audio.cpp and the unit tests call exactly these functions.
#pragma once
#include <glm/glm.hpp>

namespace wl::audio {

inline constexpr float kMuteFadeSeconds = .15f;   // a full mute or unmute takes this long: quick, but without a click

// Moves the mute gain towards 0 (muted) or 1 (audible) along a straight line that takes kMuteFadeSeconds end to end, and lands
// exactly on 0 or 1. It is the last stage of the mix, so it silences everything the game plays.
float muteGainStep(float gain, bool muted, float dt);

// Loudness of a source at `distance` metres: 1 inside `refDist`, then falling like refDist / (refDist + rolloff * (d - refDist)), and
// brought smoothly down to exactly 0 at `maxDist` (the last quarter of the range is a cosine fade, so a call never cuts off).
float distanceGain(float distance, float maxDist, float refDist = 4.f, float rolloff = 1.1f);

// Where a source lies across the listener's view: -1 fully left, +1 fully right, 0 ahead or behind. The listener faces `yaw`
// (yaw 0 looks along +Z; the forward vector is (sin yaw, cos yaw), as everywhere in the game). Very near sources are brought
// towards the centre so that walking past one does not flip it from ear to ear.
float panFor(glm::vec3 listener, float yaw, glm::vec3 source);

// Constant-power stereo gains for a pan in -1..1.
void panGains(float pan, float& left, float& right);

// One-pole low-pass coefficient (0..1, larger = brighter) for a sound that has travelled `distance` metres through air and, if
// `occlusion` (0 clear .. 1 fully blocked) is more than 0, past terrain: distant sounds lose their high frequencies, blocked ones more so.
float airLowpassCoef(float distance, float occlusion, float sampleRate);

// Level change from a blocked line of sight: 1 clear, down to `blockedGain` when fully blocked.
float occlusionGain(float occlusion, float blockedGain = .45f);

float dbToGain(float db);
float semitonesToRate(float semitones);

}  // namespace wl::audio
