// The simulated camera: settings ladders, exposure modes, one-shot manual focus, handheld sway.
#pragma once
#include <string>

#include "core/platform.hpp"
#include "camera/optics/optics.hpp"

namespace wl::photo {

enum class ExposureMode { Manual, AperturePriority, ShutterPriority };

// Focus is manual. Nothing in the camera focuses by itself: there is no continuous autofocus, no subject detection, no target lock and
// no tracking. Pressing F measures, once, the distance to whatever is under the reticle (the centre of the frame); the lens then
// drives to that distance and stays there until the player presses F again or turns the focus ring.
//   Idle     the focus is wherever it was left (never set, or moved by the focus ring)
//   Hunting  the lens is driving to the distance F measured (a fraction of a second)
//   Locked   the lens has arrived: the confirm beep and a green reticle
//   Failed   F found nothing to focus on (sky) or a subject nearer than the lens can focus; the focus did not change
enum class FocusState { Idle, Hunting, Locked, Failed };

struct CameraSettings {
    int lens = 1;
    float focal = 200.f;
    int shutterIdx = 0, apertureIdx = 0, isoIdx = 0;
    float wbKelvin = 5500.f;
    float exposureComp = 0.f;
    ExposureMode mode = ExposureMode::AperturePriority;
    bool clipWarn = false;
};

// Where focus is measured: the centre of the frame, which is where the reticle is drawn.
inline constexpr glm::vec2 kReticleUv{.5f, .5f};
// Seconds the red "nothing to focus on" reticle stays up.
inline constexpr float kFocusFailSeconds = 1.2f;

class CameraRig {
public:
    CameraRig();
    CameraSettings s;
    bool raised = false;
    float focusM = 30.f;         // where the lens is focused now
    FocusState focus = FocusState::Idle;
    float focusTargetM = 30.f;   // where the last F asked the lens to go
    float focusFromInv = 0.f, focusPullT = 0.f, focusPullDur = .15f;   // the pull in progress: start (1/m), seconds so far, seconds in all
    float focusFailT = 0.f;      // seconds left of the red reticle after a failed F
    bool focusTooClose = false;  // the last failure was a subject nearer than this lens can focus
    float raiseAnim = 0.f;
    float shake = 0.f;

    float shutter() const { return shutterStops()[s.shutterIdx]; }
    float aperture() const { return apertureStops()[s.apertureIdx]; }
    float iso() const { return isoStops()[s.isoIdx]; }
    const Lens& lens() const { return lensCatalogue()[s.lens]; }
    float fovY() const { return fovVertical(s.focal); }
    float settingsEv() const { return ev100(aperture(), shutter(), iso()); }
    float preExposure() const { return exposureH(settingsEv()); }
    float swayRms(bool braced) const { return handheldSway(s.focal, braced); }

    // `probedDistM` is the scene depth under the reticle as last read back from the renderer (1e6 when there is nothing there).
    // It is read only on the frame F is pressed; at no other time does it influence the focus.
    void update(const Input& in, float dt, float sceneEv, float probedDistM, bool crouched);
    void setLens(int idx);
    void clampApertureToLens();
    glm::vec2 reticleUv() const { return kReticleUv; }

    // One-shot focus on a measured distance (what F does). Returns false, leaving the focus distance alone, if there is nothing to
    // focus on (beyond 5 km: sky) or the subject is nearer than the lens can focus.
    bool focusOnce(float measuredM);
    // Moves the lens towards focusTargetM at the lens's focus speed while Hunting; becomes Locked on arrival. Nothing re-measures.
    void driveFocus(float dt);
    // The focus ring: moves focus through dioptre space (1/m), positive = nearer. Leaves the state Idle.
    void turnFocusRing(float dioptres);

    // Sway offset for the view at time t, radians (yaw, pitch).
    glm::vec2 swayAt(double t, bool braced) const;
    bool shutterReleaseEvent = false;
    float meterOffset = 0.f;
};

}  // namespace wl::photo
