#include "photo/camera_rig.hpp"

#include <algorithm>
#include <cmath>

#include "wildlife/wildlife.hpp"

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
    focusM = std::max(focusM, l.minFocusM);
}

glm::vec2 CameraRig::swayAt(double t, bool braced) const {
    float rms = swayRms(braced);
    // Slow breathing and a little hand tremor: a sum of incommensurate sines, repeatable from t.
    float x = float(std::sin(t * .73) * .55 + std::sin(t * 2.31 + 1.2) * .3 + std::sin(t * 6.1 + .4) * .18);
    float y = float(std::sin(t * .91 + 2.1) * .55 + std::sin(t * 1.87 + .3) * .3 + std::sin(t * 7.3 + 1.7) * .15);
    return glm::vec2(x, y) * rms * 3.f;
}

static void stepLadder(int& idx, int delta, int maxIdx) { idx = std::clamp(idx + delta, 0, maxIdx); }

void CameraRig::update(const Input& in, float dt, float sceneEv, float probedDist, const glm::vec3& camPos, const glm::vec3& rayDir, wildlife::Wildlife& wild, bool crouched) {
    (void)crouched;
    shutterReleaseEvent = false;
    if (in.pressed[int(Action::RaiseCamera)]) {
        raised = !raised;
        if (!raised) { focus = FocusState::Idle; halfPressed = false; }
    }
    raiseAnim += ((raised ? 1.f : 0.f) - raiseAnim) * std::min(1.f, dt * 10.f);
    auto press = [&](Action a) { return in.pressed[int(a)]; };
    if (!raised) return;

    // --- lens, zoom ---
    if (press(Action::LensNext)) setLens((s.lens + 1) % int(lensCatalogue().size()));
    const Lens& l = lens();
    if (l.fMax > l.fMin) {
        float zoomSpeed = 1.f + dt * 1.6f;
        if (in.down[int(Action::ZoomIn)]) s.focal = std::min(l.fMax, s.focal * zoomSpeed);
        if (in.down[int(Action::ZoomOut)]) s.focal = std::max(l.fMin, s.focal / zoomSpeed);
        if (in.scroll != 0 && s.af != AfMode::Manual) s.focal = std::clamp(s.focal * std::pow(1.08f, in.scroll), l.fMin, l.fMax);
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
    if (press(Action::AfMode)) s.af = AfMode((int(s.af) + 1) % 3);
    if (press(Action::AfPointCycle)) s.afPoint = (s.afPoint + 1) % 9;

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
    halfPressed = in.down[int(Action::ShutterHalf)] || in.down[int(Action::ShutterFull)];
    bool halfEdge = in.pressed[int(Action::ShutterHalf)] || in.pressed[int(Action::ShutterFull)];
    if (s.af == AfMode::Manual) {
        focus = FocusState::Idle;
        // Scroll wheel and , . keys drive focus in dioptre space, like a real focus ring's non-linear scale.
        float invF = 1.f / focusM;
        float delta = (in.down[int(Action::ManualFocusFar)] ? -1.f : 0.f) + (in.down[int(Action::ManualFocusNear)] ? 1.f : 0.f);
        invF += delta * dt * .12f + in.scroll * .008f;
        invF = std::clamp(invF, 1.f / 2000.f, 1.f / l.minFocusM);
        focusM = 1.f / invF;
        focusSubject = 0;
    } else {
        if (halfEdge) {
            focus = FocusState::Hunting;
            focusSubject = 0;
        }
        if (halfPressed && (focus == FocusState::Hunting || s.af == AfMode::ContinuousAF)) {
            // AF ray: the selected point's direction. The sensor reads scene depth there; a nearby animal
            // along that ray is picked up by a simple proximity test (not "AI subject detection").
            auto hit = wild.raycast(camPos, rayDir, 2500.f);
            float target = probedDist;
            int subj = 0;
            if (hit.animal > 0 && probedDist > hit.distance * .45f) {
                subj = hit.animal;
                target = glm::distance(camPos, wild.subjectPoint(subj));
            } else if (focusSubject > 0 && s.af == AfMode::ContinuousAF) {
                // Tracking: keep following the acquired animal while it drifts within the frame.
                glm::vec3 p = wild.subjectPoint(focusSubject);
                target = glm::distance(camPos, p);
                subj = focusSubject;
            }
            focusTargetM = std::max(target, l.minFocusM);
            focusSubject = subj;
            float cur = 1.f / focusM, want = 1.f / focusTargetM;
            float step = l.afSpeed * .1f * dt;
            float err = want - cur;
            cur += std::clamp(err, -step, step);
            focusM = 1.f / cur;
            // Locked when the remaining blur at the target is below the acceptable circle of confusion.
            float coc = cocMm(s.focal, aperture(), focusM, focusTargetM);
            if (coc < kCocLimitMm * .8f) {
                focus = FocusState::Locked;
            } else if (focus == FocusState::Locked && coc > kCocLimitMm * 2.f) {
                focus = FocusState::Hunting;
            }
            // Sky, or too close: nothing to focus on.
            if (probedDist > 5000.f || target < l.minFocusM * .98f) focus = FocusState::Failed;
        }
        if (!halfPressed && focus != FocusState::Locked) focus = FocusState::Idle;
    }
    if (in.pressed[int(Action::ShutterFull)]) shutterReleaseEvent = true;
}

}  // namespace wl::photo
