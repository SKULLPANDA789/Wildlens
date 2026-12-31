// Photograph capture. Instead of a blur post-effect, a photo is the average of many sub-frames: each sub-frame
// samples a point on the real lens aperture (thin-lens shear about the focus plane) and an instant inside the exposure.
// That gives correct depth of field, bokeh and subject/camera motion blur from the same f-number and shutter speed.
//
// Resolution and responsiveness (Sprint 3). The sensor frame is 3:2 and the photograph is genuinely rendered at the chosen
// size: 1800x1200, 3000x2000 or 3840x2560 (the "4K" long edge of a 3:2 frame; not 3840x2160). Large frames are rendered in
// TILES: each tile is the exact sub-rectangle of the full frame's off-axis projection, with a margin for screen-space effects,
// so field of view, perspective and the lens/time/jitter samples are identical across tiles. Every tile's centre is copied into
// one full-size HDR image and the "develop" pass (bloom, white balance, sensor noise, vignette) runs once over the whole frame,
// so nothing can show a seam. The work is a JOB advanced a bounded amount per game frame (step), so the game stays responsive
// and can cancel; capture() is the blocking wrapper used by tests.
#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "camera/rig/camera_rig.hpp"
#include "camera/photography/evaluate.hpp"
#include "camera/photography/png_meta.hpp"
#include "rendering/renderer/renderer.hpp"
#include "wildlife/shared/wildlife.hpp"

namespace wl::photo {

struct CaptureResolution { const char* name; int w, h; };
const std::vector<CaptureResolution>& captureResolutions();   // [0] Standard 1800x1200, [1] High 3000x2000, [2] 4K long edge 3840x2560
int clampResolutionIndex(int i);

struct Photo {
    int number = 0;
    std::shared_ptr<gl::Texture> texture;
    int width = 0, height = 0;
    std::string lensName;
    float focal = 0, aperture = 0, shutter = 0, iso = 0, wb = 0, focusM = 0, ev = 0, exposureComp = 0;
    FocusState focusState = FocusState::Idle;
    double captureTime = 0;
    float sunElevationDeg = 0, sunAzimuthDeg = 0;   // the fixed daylight at the moment of capture (never changes within or between photographs)
    std::string subjectSpeciesId, subjectName;
    PhotoMeasure measure;
    Evaluation eval;
    std::string filePath;
    bool saved = false;
    float histogram[256]{};
    float captureMs = 0;            // total wall time of the job, including time the game spent drawing between steps
    float workMs = 0;               // time spent inside capture steps (rendering, readback, analysis)
    int tiles = 1, subFrames = 0;
    float peakMB = 0;               // estimate of GPU + CPU memory the job held at its peak
    std::string resolutionName;
    TextEntries meta;               // exactly what was written into the PNG
};

struct CaptureInput {
    glm::vec3 pos{0};
    float yaw = 0, pitch = 0;
    bool braced = false;
    double simTime = 0;
    float frameExtra = 0;
    int subFrames = 32;
    int resolution = 0;             // index into captureResolutions()
    int forceTile = 0;              // tests: render with tiles of this core width even when the frame would fit in one (0 = automatic)
    std::string weather;            // preset name, for the metadata
    std::string version;            // game version string, for the metadata
};

class PhotoCapture {
public:
    PhotoCapture();
    ~PhotoCapture();
    bool init(render::Renderer& r);

    // Starts a job. Everything it needs from the game (camera, lens settings, time, animal state) is snapshotted here, so the
    // photograph is of this instant however long it takes to render. False if a job is already running.
    bool begin(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number);
    // Advances the job by about `budgetMs` of real time (always at least one unit of work). True once the job has ended.
    bool step(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, float budgetMs);
    void cancel();
    bool active() const;
    float progress() const;                    // 0..1
    std::string statusText() const;            // "Rendering tile 7/25, sub-frame 12/40"
    bool resultReady() const;                  // an ended job produced a photograph
    bool wasCancelled() const;
    bool wasFailed() const;
    Photo takeResult();

    // Blocking: begin + step until done. Used by tests and tools.
    Photo capture(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number);
    // Waits for any PNG still being written on a worker thread.
    void flushWrites();

    struct Job;   // the state of the running job (defined in capture.cpp)
private:
    std::unique_ptr<Job> job_;
    std::unique_ptr<render::Targets> tileT_, fullT_;   // tile render targets; lean full-frame HDR + bloom for the develop pass
    gl::Texture accum, finalTex;
    gl::Framebuffer fbAccum, fbFinal;
    gl::Program pAccum;
    std::vector<std::thread> writers_;
    void releaseTargets();
    bool allocate(Job& j);
    void renderUnit(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, Job& j);
    void finishTile(Job& j);
    void develop(render::Renderer& r, Job& j);
    void analyse(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, Job& j);
    void encode(Job& j);
};

}  // namespace wl::photo
