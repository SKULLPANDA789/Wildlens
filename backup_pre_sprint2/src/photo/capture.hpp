// Photograph capture. Instead of a blur post-effect, a photo is the average of many sub-frames: each sub-frame
// samples a point on the real lens aperture (thin-lens shear about the focus plane) and an instant inside the exposure.
// That gives correct depth of field, bokeh and subject/camera motion blur from the same f-number and shutter speed.
#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

#include "photo/camera_rig.hpp"
#include "photo/evaluate.hpp"
#include "render/renderer.hpp"
#include "wildlife/wildlife.hpp"

namespace wl::photo {

struct Photo {
    int number = 0;
    std::shared_ptr<gl::Texture> texture;
    int width = 0, height = 0;
    std::string lensName;
    float focal = 0, aperture = 0, shutter = 0, iso = 0, wb = 0, focusM = 0, ev = 0, exposureComp = 0;
    FocusState focusState = FocusState::Idle;
    double captureTime = 0;
    float gameHour = 0;
    std::string subjectSpeciesId, subjectName;
    PhotoMeasure measure;
    Evaluation eval;
    std::string filePath;
    bool saved = false;
    float histogram[256]{};
    float captureMs = 0;
};

struct CaptureInput {
    glm::vec3 pos{0};
    float yaw = 0, pitch = 0;
    bool braced = false;
    double simTime = 0;
    float frameExtra = 0;
    int subFrames = 32;
};

class PhotoCapture {
public:
    bool init(render::Renderer& r);
    Photo capture(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number);
    render::Targets& targets() { return t_; }
private:
    render::Targets t_;
    gl::Texture accum;
    gl::Framebuffer fbAccum, fbFinal;
    gl::Program pAccum;
    gl::Texture finalTex;
};

}  // namespace wl::photo
