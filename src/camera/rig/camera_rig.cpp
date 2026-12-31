#include "camera/rig/camera_rig.hpp"

#include <algorithm>
#include <cmath>

namespace wl::photo {

CameraRig::CameraRig() {
    s.shutterIdx = nearestStop(shutterStops(), 1 / 500.f);
    s.apertureIdx = nearestStop(apertureStops(), 5.6f);
    s.isoIdx = nearestStop(isoStops(), 400.f);
    setLens(1);
}

void CameraRig::clampApertureToLens() {
    float widest = widestAperture(lens(), s.focal);
    int lo = 0;
    auto& a = apertureStops();
    while (lo + 1 < int(a.size()) && a[lo] < widest - .05f) lo++;
    int hi = int(a.size()) - 1;
    while (hi > 0 && a[hi] > lens().nSmallest + .05f) hi--;
    s.apertureIdx = std::clamp(s.apertureIdx, lo, hi);
}

void CameraRig::setLens(int idx) {
    s.lens = idx;
    const Lens& l = lens();
    s.focal = std::clamp(s.focal, l.fMin, l.fMax);
    clampApertureToLens();
    focusM = std::max(focusM, l.minFocusM);   // a lens cannot be focused nearer than it allows; it is otherwise left where it was
}

glm::vec2 CameraRig::swayAt(double t, bool braced) const {
    float rms = swayRms(braced);
    // Slow breathing and a little hand tremor: a sum of incommensurate sines, repeatable from t.
    float x = float(std::sin(t * .73) * .55 + std::sin(t * 2.31 + 1.2) * .3 + std::sin(t * 6.1 + .4) * .18);
    float y = float(std::sin(t * .91 + 2.1) * .55 + std::sin(t * 1.87 + .3) * .3 + std::sin(t * 7.3 + 1.7) * .15);
    return glm::vec2(x, y) * rms * 3.f;
}

bool CameraRig::focusOnce(float measuredM) {
    const Lens& l = lens();
    focusTooClose = false;
    if (!(measuredM < 5000.f)) {   // sky, or nothing measurable (also catches NaN): there is no subject to focus on
        focus = FocusState::Failed;
        focusFailT = kFocusFailSeconds;
        return false;
    }
    if (measuredM < l.minFocusM * .98f) {   // nearer than this lens can focus
        focus = FocusState::Failed;
        focusFailT = kFocusFailSeconds;
        focusTooClose = true;
        return false;
    }
    focusTargetM = std::max(measuredM, l.minFocusM);
    focus = FocusState::Hunting;
    // The pull: in dioptre space, like a real focus motor's travel, at this lens's focus speed, and never quicker than a motor can
    // start and stop (0.15 s) nor slower than 1.2 s.
    focusFromInv = 1.f / focusM;
    focusPullT = 0.f;
    focusPullDur = std::clamp(std::abs(1.f / focusTargetM - focusFromInv) / (l.afSpeed * .2f), .15f, 1.2f);
    return true;
}

void CameraRig::driveFocus(float dt) {
    if (focus != FocusState::Hunting) return;
    focusPullT += dt;
    const float t = std::min(1.f, focusPullT / focusPullDur), e = t * t * (3.f - 2.f * t);   // eased: no jerk at either end, no overshoot
    if (t >= 1.f) {
        focusM = focusTargetM;
        focus = FocusState::Locked;
    } else {
        focusM = 1.f / (focusFromInv + (1.f / focusTargetM - focusFromInv) * e);
    }
}

void CameraRig::turnFocusRing(float dioptres) {
    float invF = 1.f / focusM + dioptres;
    invF = std::clamp(invF, 1.f / 2000.f, 1.f / lens().minFocusM);
    focusM = 1.f / invF;
    focus = FocusState::Idle;   // set by hand: not a measured distance
}

static void stepLadder(int& idx, int delta, int maxIdx) { idx = std::clamp(idx + delta, 0, maxIdx); }

void CameraRig::update(const Input& in, float dt, float sceneEv, float probedDistM, bool crouched) {
    (void)crouched;
    shutterReleaseEvent = false;
    if (in.pressed[int(Action::RaiseCamera)]) {
        raised = !raised;
        if (!raised) focus = FocusState::Idle;   // lowering the camera stops the lens; the distance it was set to is kept
    }
    raiseAnim += ((raised ? 1.f : 0.f) - raiseAnim) * std::min(1.f, dt * 10.f);
    auto press = [&](Action a) { return in.pressed[int(a)]; };
    if (!raised) return;

    // --- lens, zoom ---
    // Zooming never touches the focus distance: like a parfocal zoom, what was sharp stays sharp, and only the depth of field
    // (shallower at the long end) and the framing change.
    if (press(Action::LensNext)) setLens((s.lens + 1) % int(lensCatalogue().size()));
    const Lens& l = lens();
    if (l.fMax > l.fMin) {
        float zoomSpeed = 1.f + dt * 1.6f;
        if (in.down[int(Action::ZoomIn)]) s.focal = std::min(l.fMax, s.focal * zoomSpeed);
        if (in.down[int(Action::ZoomOut)]) s.focal = std::max(l.fMin, s.focal / zoomSpeed);
        if (in.scroll != 0) s.focal = std::clamp(s.focal * std::pow(1.08f, in.scroll), l.fMin, l.fMax);
    }
    clampApertureToLens();

    // --- exposure controls ---
    int shMax = int(shutterStops().size()) - 1, isoMax = int(isoStops().size()) - 1;
    bool canSetShutter = s.mode != ExposureMode::AperturePriority, canSetAperture = s.mode != ExposureMode::ShutterPriority;
    if (press(Action::ModeCycle)) s.mode = ExposureMode((int(s.mode) + 1) % 3);
    if (canSetShutter) {
        if (press(Action::ShutterFaster)) stepLadder(s.shutterIdx, 1, shMax);
        if (press(Action::ShutterSlower)) stepLadder(s.shutterIdx, -1, shMax);
    }
    if (canSetAperture) {
        if (press(Action::ApertureWider)) stepLadder(s.apertureIdx, -1, int(apertureStops().size()) - 1);
        if (press(Action::ApertureNarrower)) stepLadder(s.apertureIdx, 1, int(apertureStops().size()) - 1);
        clampApertureToLens();
    }
    if (press(Action::IsoUp)) stepLadder(s.isoIdx, 1, isoMax);
    if (press(Action::IsoDown)) stepLadder(s.isoIdx, -1, isoMax);
    if (press(Action::ExposureCompUp)) s.exposureComp = std::min(3.f, s.exposureComp + 1.f / 3.f);
    if (press(Action::ExposureCompDown)) s.exposureComp = std::max(-3.f, s.exposureComp - 1.f / 3.f);
    if (press(Action::WbUp)) s.wbKelvin = std::min(10000.f, s.wbKelvin + 200.f);
    if (press(Action::WbDown)) s.wbKelvin = std::max(2500.f, s.wbKelvin - 200.f);
    if (press(Action::ToggleClipWarning)) s.clipWarn = !s.clipWarn;

    // Semi-automatic modes solve for the free setting from the meter + compensation.
    float targetEv = sceneEv - s.exposureComp;
    if (s.mode == ExposureMode::AperturePriority) {
        float t = aperture() * aperture() / std::pow(2.f, targetEv) * 100.f / iso();
        s.shutterIdx = nearestStop(shutterStops(), t);
    } else if (s.mode == ExposureMode::ShutterPriority) {
        float n = std::sqrt(std::pow(2.f, targetEv) * shutter() * iso() / 100.f);
        s.apertureIdx = nearestStop(apertureStops(), n);
        clampApertureToLens();
    }
    meterOffset = meterOffsetStops(sceneEv, settingsEv());

    // --- focus ---
    // Manual. The only things that change the focus distance are F (once, below) and the focus ring. In particular the shutter
    // button does not focus, and nothing re-measures after F: a subject that moves, or the camera turning away, leaves the focus where
    // it was set.
    focusFailT = std::max(0.f, focusFailT - dt);
    if (focus == FocusState::Failed && focusFailT <= 0.f) focus = FocusState::Idle;
    if (raiseAnim > .6f && press(Action::Focus)) focusOnce(probedDistM);   // the depth under the reticle, read now, once
    driveFocus(dt);
    const float ring = (in.down[int(Action::ManualFocusNear)] ? 1.f : 0.f) - (in.down[int(Action::ManualFocusFar)] ? 1.f : 0.f);
    if (ring != 0.f) turnFocusRing(ring * dt * .12f);
    if (in.pressed[int(Action::ShutterFull)]) shutterReleaseEvent = true;
}

}  // namespace wl::photo
