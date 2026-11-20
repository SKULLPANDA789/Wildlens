// The simulated camera: settings ladders, exposure modes, autofocus state machine, handheld sway.
#pragma once
#include <string>

#include "core/platform.hpp"
#include "photo/optics.hpp"

namespace wl::wildlife { class Wildlife; }

namespace wl::photo {

enum class ExposureMode { Manual, AperturePriority, ShutterPriority };
enum class AfMode { SingleAF, ContinuousAF, Manual };
enum class FocusState { Idle, Hunting, Locked, Failed };

struct CameraSettings {
    int lens = 1;
    float focal = 200.f;
    int shutterIdx = 0, apertureIdx = 0, isoIdx = 0;
    float wbKelvin = 5500.f;
    float exposureComp = 0.f;
    ExposureMode mode = ExposureMode::AperturePriority;
    AfMode af = AfMode::ContinuousAF;
    int afPoint = 0;      // index into kAfPoints
    bool clipWarn = false;
};

inline constexpr glm::vec2 kAfPoints[9] = {{.5f, .5f}, {.33f, .5f}, {.67f, .5f}, {.5f, .33f}, {.5f, .67f}, {.33f, .33f}, {.67f, .33f}, {.33f, .67f}, {.67f, .67f}};

class CameraRig {
public:
    CameraRig();
    CameraSettings s;
    bool raised = false;
    float focusM = 30.f;
    FocusState focus = FocusState::Idle;
    int focusSubject = 0;       // animal id when focus sits on one
    float focusTargetM = 30.f;
    bool halfPressed = false;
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

    void update(const Input& in, float dt, float sceneEv, float probedDist, const glm::vec3& camPos, const glm::vec3& rayDir, wildlife::Wildlife& wild, bool crouched);
    void setLens(int idx);
    void clampApertureToLens();
    glm::vec2 afPointUv() const { return kAfPoints[s.afPoint]; }
    // Sway offset for the view at time t, radians (yaw, pitch).
    glm::vec2 swayAt(double t, bool braced) const;
    bool shutterReleaseEvent = false;
    float meterOffset = 0.f;
};

}  // namespace wl::photo
