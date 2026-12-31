// Camera mathematics. Pure functions, unit-tested. Assumes a 36x24 mm full-frame sensor.
//
// Exposure model (documented approximation, not a RAW pipeline):
//   EV100 = log2(N^2 / t * 100 / S), and scene luminance L [cd/m2] maps to sensor signal
//   signal = L * H with H = 1 / (1.2 * 2^EV100)  (saturation-based speed, Lagarde & de Rousiers 2014).
//   Scene lighting is in physical units, so "sunny 16" lands near correct exposure in-game.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace wl::photo {

inline constexpr float kSensorW = 36.f, kSensorH = 24.f;  // mm
inline constexpr float kCocLimitMm = 0.03f;               // conventional full-frame circle of confusion

struct Lens {
    std::string name;
    float fMin, fMax;        // focal range, mm
    float nAtMin, nAtMax;    // widest aperture at each end (variable-aperture zooms)
    float nSmallest;
    float minFocusM;
    float afSpeed;           // focus-distance change, in dioptres per second
};
const std::vector<Lens>& lensCatalogue();

float fovVertical(float focalMm);                  // radians
float widestAperture(const Lens& l, float focalMm);

float ev100(float aperture, float shutterS, float iso);
float exposureH(float ev);                         // sensor signal per cd/m2
// Positive = the shot will be brighter than the meter's mid-grey target.
float meterOffsetStops(float sceneEv100, float settingsEv100);

// Thin-lens circle of confusion on the sensor, mm, for an object at subjectM with focus at focusM.
float cocMm(float focalMm, float aperture, float focusM, float subjectM);
float apertureDiameterM(float focalMm, float aperture);
struct DofRange { float nearM, farM; };
DofRange depthOfField(float focalMm, float aperture, float focusM);

// Von Kries gains for "as-shot" white balance relative to the renderer's D55 working white.
glm::vec3 whiteBalanceGains(float kelvin);
glm::vec3 kelvinToLinearRgb(float kelvin);

// Sensor noise standard deviations (in signal units at mid-grey), monotonically rising with ISO.
float noiseSigma(float iso);

// Standard third-stop ladders; index helpers clamp at the ends.
const std::vector<float>& shutterStops();   // seconds, longest → shortest
const std::vector<float>& apertureStops();  // f-numbers, wide → narrow
const std::vector<float>& isoStops();
std::string shutterLabel(float seconds);
int nearestStop(const std::vector<float>& ladder, float v);

// Handheld blur rule: sway amplitude in radians (RMS) for focal length, with crouch stabilisation.
float handheldSway(float focalMm, bool braced);

}  // namespace wl::photo
