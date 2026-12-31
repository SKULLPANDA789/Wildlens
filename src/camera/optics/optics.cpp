#include "camera/optics/optics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl::photo {

const std::vector<Lens>& lensCatalogue() {
    static const std::vector<Lens> lenses = {
        {"24-70mm f/2.8", 24, 70, 2.8f, 2.8f, 22, 0.38f, 3.0f},
        {"100-400mm f/4.5-5.6", 100, 400, 4.5f, 5.6f, 32, 0.98f, 1.6f},
        {"600mm f/4", 600, 600, 4.f, 4.f, 32, 4.2f, 0.9f},
    };
    return lenses;
}

float fovVertical(float f) { return 2.f * std::atan(kSensorH * .5f / f); }

float widestAperture(const Lens& l, float f) {
    if (l.fMax <= l.fMin) return l.nAtMin;
    float t = std::clamp((f - l.fMin) / (l.fMax - l.fMin), 0.f, 1.f);
    return l.nAtMin + (l.nAtMax - l.nAtMin) * t;
}

float ev100(float n, float t, float s) { return std::log2(n * n / t * 100.f / s); }
float exposureH(float ev) { return 1.f / (1.2f * std::pow(2.f, ev)); }
float meterOffsetStops(float scene, float settings) { return scene - settings; }

float cocMm(float f, float n, float focusM, float subjectM) {
    float s1 = std::max(focusM * 1000.f, f * 1.01f), s2 = std::max(subjectM * 1000.f, 1.f);
    return std::abs(s2 - s1) / s2 * (f * f) / (n * (s1 - f));
}
float apertureDiameterM(float f, float n) { return f / n * 1e-3f; }

DofRange depthOfField(float f, float n, float focusM) {
    float s = focusM * 1000.f, H = f * f / (n * kCocLimitMm) + f;
    DofRange r;
    r.nearM = s * (H - f) / (H + s - 2 * f) * 1e-3f;
    r.farM = s >= H ? 1e9f : s * (H - f) / (H - s) * 1e-3f;
    return r;
}

// Tanner Helland's fit, then linearised. Good enough for white-balance intent.
glm::vec3 kelvinToLinearRgb(float kelvin) {
    float t = std::clamp(kelvin, 1500.f, 15000.f) / 100.f;
    float r = t <= 66 ? 255.f : 329.698727446f * std::pow(t - 60.f, -0.1332047592f);
    float g = t <= 66 ? 99.4708025861f * std::log(t) - 161.1195681661f : 288.1221695283f * std::pow(t - 60.f, -0.0755148492f);
    float b = t >= 66 ? 255.f : (t <= 19 ? 0.f : 138.5177312231f * std::log(t - 10.f) - 305.0447927307f);
    auto lin = [](float c) { c = std::clamp(c / 255.f, 0.f, 1.f); return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
    return {lin(r), lin(g), lin(b)};
}

glm::vec3 whiteBalanceGains(float kelvin) {
    glm::vec3 shot = kelvinToLinearRgb(kelvin), ref = kelvinToLinearRgb(5500.f);
    glm::vec3 g = ref / glm::max(shot, glm::vec3(1e-4f));   // low K setting = "tungsten" = cooler image
    return g / (0.2126f * g.r + 0.7152f * g.g + 0.0722f * g.b);
}

float noiseSigma(float iso) { return 0.0035f * std::sqrt(std::max(iso, 50.f) / 100.f) + 0.00012f * (iso / 100.f); }

const std::vector<float>& shutterStops() {
    static const std::vector<float> s = [] {
        std::vector<float> v;
        for (float d : {4.f, 3.2f, 2.5f, 2.f, 1.6f, 1.3f, 1.f}) v.push_back(d);
        for (float d : {1.3f, 1.6f, 2.f, 2.5f, 3.2f, 4.f, 5.f, 6.f, 8.f, 10.f, 13.f, 15.f, 20.f, 25.f, 30.f, 40.f, 50.f, 60.f, 80.f, 100.f, 125.f, 160.f, 200.f, 250.f,
                        320.f, 400.f, 500.f, 640.f, 800.f, 1000.f, 1250.f, 1600.f, 2000.f, 2500.f, 3200.f, 4000.f, 5000.f, 6400.f, 8000.f})
            v.push_back(1.f / d);
        return v;
    }();
    return s;
}
const std::vector<float>& apertureStops() {
    static const std::vector<float> a = {2.8f, 3.2f, 3.5f, 4.f, 4.5f, 5.f, 5.6f, 6.3f, 7.1f, 8.f, 9.f, 10.f, 11.f, 13.f, 14.f, 16.f, 18.f, 20.f, 22.f, 25.f, 29.f, 32.f};
    return a;
}
const std::vector<float>& isoStops() {
    static const std::vector<float> i = {100, 125, 160, 200, 250, 320, 400, 500, 640, 800, 1000, 1250, 1600, 2000, 2500, 3200, 4000, 5000, 6400, 8000, 10000, 12800, 16000, 20000, 25600};
    return i;
}

std::string shutterLabel(float s) {
    char b[32];
    if (s >= 0.3f) std::snprintf(b, sizeof b, "%.3g\"", s);
    else std::snprintf(b, sizeof b, "1/%d", int(std::round(1.f / s)));
    return b;
}

int nearestStop(const std::vector<float>& l, float v) {
    int best = 0; float bd = 1e9f;
    for (int i = 0; i < int(l.size()); i++) {
        float d = std::abs(std::log2(l[i] / v));
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

float handheldSway(float f, bool braced) {
    // Calibrated so that the 1/focal-length rule of thumb yields roughly one CoC-limit of blur at the sensor.
    const float rad = 0.0006f * std::sqrt(50.f / std::max(f, 24.f));
    return rad * (braced ? 0.45f : 1.f);
}

}  // namespace wl::photo
