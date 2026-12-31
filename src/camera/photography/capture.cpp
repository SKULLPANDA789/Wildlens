#include "camera/photography/capture.hpp"

#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.hpp"
#include "camera/photography/png_meta.hpp"

// stb_image_write keeps this out of its public header; stb declares its functions extern "C" under C++ (see stb_write_decl.cpp).
extern "C" unsigned char* stbi_write_png_to_mem(const unsigned char* pixels, int stride_bytes, int x, int y, int n, int* out_len);

namespace wl::photo {

using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;
using Clock = std::chrono::steady_clock;

static constexpr int kAnaW = 960, kAnaH = 640;   // resolution of the subject-analysis pass (masks and depth), whatever the photograph's size

const std::vector<CaptureResolution>& captureResolutions() {
    static const std::vector<CaptureResolution> r = {{"Standard 1800 x 1200", 1800, 1200}, {"High 3000 x 2000", 3000, 2000}, {"4K long edge 3840 x 2560", 3840, 2560}};
    return r;
}
// An index that does not exist falls back to the standard frame (never to the largest, which is the most memory-hungry).
int clampResolutionIndex(int i) { return (i < 0 || i >= int(captureResolutions().size())) ? 0 : i; }

enum class Phase { Tiles, Develop, Analysis, Encode, Done };

struct PhotoCapture::Job {
    Phase phase = Phase::Tiles;
    CaptureInput in;
    CameraRig rig;
    std::string outDir;
    int number = 0;
    int W = 0, H = 0;                       // photograph size
    int coreW = 0, coreH = 0, margin = 0;   // tile core and the extra border rendered around it
    int tw = 0, th = 0;                     // rendered tile size = core + 2 * margin
    int tilesX = 1, tilesY = 1, tiles = 1;
    int subFrames = 0, tile = 0, sub = 0;
    float focal = 0, N = 0, shutter = 0, iso = 0, focusM = 0, hExp = 0, fov = 0, aspect = 0, D = 0;
    float nearZ = .12f;
    mat4 baseProj{1.f};
    wildlife::Wildlife::HeadGuess guess;
    render::RenderOptions opt;
    std::vector<uint8_t> px;                // developed RGBA8, GL row order (bottom first)
    Photo ph;
    bool failed = false, cancelled = false, taken = false;
    Clock::time_point t0;
    double workMs = 0, lastUnitMs = 60;
    size_t texBytesAtStart = 0, texBytesPeak = 0;
    size_t cpuPeakBytes = 0;
};

PhotoCapture::PhotoCapture() = default;
PhotoCapture::~PhotoCapture() { flushWrites(); }

bool PhotoCapture::init(render::Renderer&) { return pAccum.load("fullscreen.vert", "accum.frag"); }

static mat4 cameraView(vec3 pos, float yaw, float pitch) {
    vec3 f(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    return glm::lookAtRH(pos, pos + f, vec3(0, 1, 0));
}

static float luma8(const uint8_t* p) { return (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255.f; }

// Maps the pixel rectangle [X0,X1) x [Y0,Y1) of a W x H image (GL order, row 0 at the bottom) onto the full -1..1 clip square.
// Multiplying a projection on the left by this gives the projection of that sub-rectangle: same camera, same lens, same
// perspective, only the window onto the image differs.
static mat4 tileTransform(float W, float H, float X0, float Y0, float X1, float Y1) {
    float nx0 = -1.f + 2.f * X0 / W, nx1 = -1.f + 2.f * X1 / W, ny0 = -1.f + 2.f * Y0 / H, ny1 = -1.f + 2.f * Y1 / H;
    mat4 T(1.f);
    T[0][0] = 2.f / (nx1 - nx0);
    T[3][0] = -(nx1 + nx0) / (nx1 - nx0);
    T[1][1] = 2.f / (ny1 - ny0);
    T[3][1] = -(ny1 + ny0) / (ny1 - ny0);
    return T;
}

static void planTiles(PhotoCapture::Job& j);
void PhotoCapture::releaseTargets() {
    tileT_.reset();
    fullT_.reset();
    accum.destroy();
    finalTex.destroy();
    fbAccum.destroy();
    fbFinal.destroy();
}

bool PhotoCapture::active() const { return job_ && job_->phase != Phase::Done; }
bool PhotoCapture::resultReady() const { return job_ && job_->phase == Phase::Done && !job_->failed && !job_->cancelled && !job_->taken; }
bool PhotoCapture::wasCancelled() const { return job_ && job_->cancelled; }
bool PhotoCapture::wasFailed() const { return job_ && job_->failed; }
Photo PhotoCapture::takeResult() {
    if (!job_) return Photo();
    job_->taken = true;
    return std::move(job_->ph);
}

float PhotoCapture::progress() const {
    if (!job_) return 0.f;
    const Job& j = *job_;
    float tilesDone = float(j.tile) * float(j.subFrames) + float(j.sub), tilesAll = float(j.tiles) * float(std::max(j.subFrames, 1));
    switch (j.phase) {
        case Phase::Tiles: return .9f * tilesDone / tilesAll;
        case Phase::Develop: return .92f;
        case Phase::Analysis: return .95f;
        case Phase::Encode: return .98f;
        case Phase::Done: return 1.f;
    }
    return 0.f;
}

std::string PhotoCapture::statusText() const {
    if (!job_) return "";
    const Job& j = *job_;
    char b[128];
    switch (j.phase) {
        case Phase::Tiles:
            if (j.tiles > 1) std::snprintf(b, sizeof b, "Rendering tile %d of %d, sample %d of %d", j.tile + 1, j.tiles, j.sub + 1, j.subFrames);
            else std::snprintf(b, sizeof b, "Rendering sample %d of %d", j.sub + 1, j.subFrames);
            return b;
        case Phase::Develop: return "Developing the image";
        case Phase::Analysis: return "Analysing the frame";
        case Phase::Encode: return "Saving the photograph";
        case Phase::Done: return "Done";
    }
    return "";
}

void PhotoCapture::cancel() {
    if (!active()) return;
    job_->cancelled = true;
    job_->phase = Phase::Done;
    releaseTargets();
    logInfo("Photo %d cancelled", job_->number);
}

void PhotoCapture::flushWrites() {
    for (auto& t : writers_) if (t.joinable()) t.join();
    writers_.clear();
}

static void planTiles(PhotoCapture::Job& j) {
    const long long pixels = (long long)j.W * j.H;
    if (j.in.forceTile <= 0 && pixels <= 2200000) {
        // Small enough for one render: no tiles, no margin, exactly the pre-Sprint-3 pipeline.
        j.coreW = j.W; j.coreH = j.H; j.margin = 0;
    } else {
        j.coreW = j.in.forceTile > 0 ? j.in.forceTile : 768;
        j.coreH = std::max(1, j.coreW * 2 / 3);   // 3:2 tiles
        j.margin = 64;                            // covers the reach of screen-space AO
    }
    j.tilesX = (j.W + j.coreW - 1) / j.coreW;
    j.tilesY = (j.H + j.coreH - 1) / j.coreH;
    j.tiles = j.tilesX * j.tilesY;
    j.tw = j.coreW + 2 * j.margin;
    j.th = j.coreH + 2 * j.margin;
}

bool PhotoCapture::allocate(Job& j) {
    releaseTargets();
    while (glGetError() != GL_NO_ERROR) {}
    j.texBytesAtStart = gl::Texture::totalBytes;
    tileT_ = std::make_unique<render::Targets>();
    tileT_->create(j.tw, j.th);
    accum.create2D(GL_RGBA32F, j.tw, j.th);
    accum.params(GL_LINEAR, GL_LINEAR);
    fbAccum.create(); fbAccum.color(0, accum);
    fullT_ = std::make_unique<render::Targets>();
    fullT_->createLean(j.W, j.H);
    finalTex.create2D(GL_RGBA8, j.W, j.H);
    fbFinal.create(); fbFinal.color(0, finalTex);
    bool ok = fbFinal.check("photoFinal") && glGetError() != GL_OUT_OF_MEMORY;
    j.texBytesPeak = gl::Texture::totalBytes - j.texBytesAtStart;
    return ok;
}

bool PhotoCapture::begin(render::Renderer&, wildlife::Wildlife& wild, world::Environment&, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number) {
    if (active()) return false;
    flushWrites();
    job_ = std::make_unique<Job>();
    Job& j = *job_;
    j.t0 = Clock::now();
    j.in = in;
    j.rig = rig;
    j.outDir = outDir;
    j.number = number;
    int res = clampResolutionIndex(in.resolution);
    if (res != in.resolution) logInfo("Photo %d: resolution %d is not available, using %s", number, in.resolution, captureResolutions()[size_t(res)].name);
    j.W = captureResolutions()[size_t(res)].w;
    j.H = captureResolutions()[size_t(res)].h;
    planTiles(j);
    if (!allocate(j) && res != 0) {   // out of memory at the large size: fall back to the standard frame instead of failing
        logError("Photo %d: could not allocate %dx%d; falling back to the standard size", number, j.W, j.H);
        res = 0;
        j.W = captureResolutions()[0].w;
        j.H = captureResolutions()[0].h;
        planTiles(j);
        if (!allocate(j)) { j.failed = true; j.phase = Phase::Done; releaseTargets(); return true; }
    } else if (!tileT_) {
        j.failed = true; j.phase = Phase::Done; return true;
    }
    j.subFrames = std::max(1, in.subFrames);
    j.focal = rig.s.focal; j.N = rig.aperture(); j.shutter = rig.shutter(); j.iso = rig.iso(); j.focusM = rig.focusM;
    j.hExp = rig.preExposure();
    j.fov = rig.fovY();
    j.aspect = float(j.W) / float(j.H);
    j.D = apertureDiameterM(j.focal, j.N);
    j.baseProj = render::reversedInfinitePerspective(j.fov, j.aspect, j.nearZ);
    j.guess = wild.saveHeadGuess();
    j.opt.quality = 2;            // photo mode: full-detail animals, fur shells, four shadow cascades, whatever the live preset is
    j.opt.shadowCascades = 4;
    j.opt.lensCascades = true;
    j.opt.grassClearRadius = 3.6f;
    j.opt.focusM = j.focusM;
    j.opt.particles = true;
    j.opt.cascadeAspect = j.aspect;   // every tile fits the cascades to the whole frame
    j.ph.number = number;
    j.ph.width = j.W; j.ph.height = j.H;
    j.ph.tiles = j.tiles; j.ph.subFrames = j.subFrames;
    j.ph.resolutionName = captureResolutions()[size_t(res)].name;
    j.ph.captureTime = in.simTime;
    j.cpuPeakBytes = size_t(j.W) * j.H * (4 + 3) + size_t(j.W) * j.H;   // RGBA readback + RGB copy for the encoder + compressed PNG
    const float clearC[4] = {0, 0, 0, 0};
    glClearNamedFramebufferfv(fbAccum.id, GL_COLOR, 0, clearC);
    logInfo("Photo %d: %s (%dx%d), %d tile(s) of %dx%d (+%d px margin), %d samples each", number, j.ph.resolutionName.c_str(), j.W, j.H, j.tiles, j.coreW, j.coreH, j.margin, j.subFrames);
    return true;
}

// One sub-frame of the current tile.
void PhotoCapture::renderUnit(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, Job& j) {
    const int i = j.sub, ix = j.tile % j.tilesX, iy = j.tile / j.tilesX;
    if (i == 0) {
        const float clearC[4] = {0, 0, 0, 0};
        glClearNamedFramebufferfv(fbAccum.id, GL_COLOR, 0, clearC);
    }
    const double golden = 2.399963229728653;
    const vec2 r2(0.7548776662f, 0.5698402910f);
    float u = (float(i) + .5f) / float(j.subFrames);
    // Vogel spiral covers the aperture evenly; time uses an independent low-discrepancy order. These depend only on i, so every
    // tile sees the same lens points, instants and sub-pixel offsets.
    float rad = std::sqrt(u) * .5f * j.D;
    float ang = float(double(i) * golden);
    vec2 lens(std::cos(ang) * rad, std::sin(ang) * rad);
    vec2 tSeq = glm::fract(vec2(.5f) + r2 * float(i + 1));
    float t = tSeq.x * j.shutter;
    vec2 jitter = tSeq - .5f;

    glm::vec2 sw = j.rig.swayAt(j.in.simTime + t, j.in.braced);
    mat4 view = cameraView(j.in.pos, j.in.yaw + sw.x, j.in.pitch + sw.y);
    // Move the pinhole across the lens in camera space, shear so that the focus plane stays registered.
    mat4 lensView = glm::translate(mat4(1.f), vec3(-lens.x, -lens.y, 0.f)) * view;
    mat4 proj = j.baseProj;
    proj[2][0] = -proj[0][0] * lens.x / j.focusM + jitter.x * 2.f / float(j.W);
    proj[2][1] = -proj[1][1] * lens.y / j.focusM + jitter.y * 2.f / float(j.H);
    // The tile: its core's pixel range, grown by the margin, as a window onto the full frame's projection.
    const float X0 = float(ix * j.coreW - j.margin), Y0 = float(iy * j.coreH - j.margin);
    mat4 T = tileTransform(float(j.W), float(j.H), X0, Y0, X0 + float(j.tw), Y0 + float(j.th));

    render::Camera cam;
    cam.view = lensView;
    cam.proj = T * proj;
    cam.projNoJitter = T * j.baseProj;
    cam.pos = vec3(glm::inverse(lensView)[3]);
    cam.nearZ = j.nearZ;
    cam.fovY = j.fov;
    cam.preExposure = j.hExp;
    cam.frameIndex = float(i);
    cam.prevViewProj = cam.proj * lensView;

    wild.restoreHeadGuess(j.guess);
    wild.buildFrame(j.in.frameExtra + t, j.in.pos, std::max(1.f, glm::radians(50.f) / j.fov));
    r.beginFrame();
    r.uploadPoses(wild.palette());
    render::RenderOptions opt = j.opt;
    opt.shadows = i == 0 || (i % 8) == 0;
    opt.reflection = i == 0;
    opt.ssao = true;
    opt.shutterTimeOffset = t;
    r.renderScene(cam, *tileT_, env, wild.draws(), opt);

    // Accumulate into the tile's running sum.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbAccum.id);
    glViewport(0, 0, j.tw, j.th);
    pAccum.use();
    pAccum.set("uScale", 1.f);
    glBindTextureUnit(0, tileT_->hdr.id);
    gl::drawFullscreen();
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);

    if (++j.sub >= j.subFrames) {
        finishTile(j);
        j.sub = 0;
        if (++j.tile >= j.tiles) j.phase = Phase::Develop;
    }
}

// Normalise the tile's sum and copy its core (without the margin) into the full-frame HDR image.
void PhotoCapture::finishTile(Job& j) {
    const int ix = j.tile % j.tilesX, iy = j.tile / j.tilesX;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, tileT_->fbHdr.id);
    glViewport(0, 0, j.tw, j.th);
    pAccum.use();
    pAccum.set("uScale", 1.f / float(j.subFrames));
    glBindTextureUnit(0, accum.id);
    gl::drawFullscreen();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    const int x0 = ix * j.coreW, y0 = iy * j.coreH, cw = std::min(j.coreW, j.W - x0), ch = std::min(j.coreH, j.H - y0);
    glCopyImageSubData(tileT_->hdr.id, GL_TEXTURE_2D, 0, j.margin, j.margin, 0, fullT_->hdr.id, GL_TEXTURE_2D, 0, x0, y0, 0, cw, ch, 1);
}

// The develop pass runs once over the whole assembled frame: bloom, white balance, sensor noise, vignette.
void PhotoCapture::develop(render::Renderer& r, Job& j) {
    tileT_.reset();   // the tile buffers are no longer needed: give the memory back before the readback
    accum.destroy();
    render::Camera devCam;
    devCam.nearZ = j.nearZ;
    render::Renderer::PostParams pp;
    pp.taa = false;
    pp.dof = false;       // depth of field comes from the lens-jittered sub-frames (the real aperture), not from a blur filter
    pp.sharpen = 0.f;     // no sharpening, ever, on a photograph: its sharpness is only what the optics, the focus and the native pixels give
    pp.wbGains = whiteBalanceGains(j.rig.s.wbKelvin);
    pp.noiseSigma = noiseSigma(j.iso);
    pp.seed = float(j.number) * 13.7f;
    pp.bloom = .03f;
    pp.vignette = .07f;
    r.postProcess(devCam, *fullT_, pp, fbFinal.id, j.W, j.H);
    j.px.resize(size_t(j.W) * j.H * 4);
    glGetTextureImage(finalTex.id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(j.px.size()), j.px.data());
    fullT_.reset();
}

// Subject analysis at a fixed 960 x 640, from the same camera at mid-exposure, so it costs the same whatever the photograph's size.
void PhotoCapture::analyse(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, Job& j) {
    const int W = j.W, H = j.H, mw = kAnaW, mh = kAnaH;
    const float focal = j.focal, N = j.N, focusM = j.focusM, shutter = j.shutter, fov = j.fov, nearZ = j.nearZ;
    const CaptureInput& in = j.in;
    const CameraRig& rig = j.rig;
    mat4 baseProj = j.baseProj;
    float tMid = shutter * .5f;
    glm::vec2 sw = rig.swayAt(in.simTime + tMid, in.braced);
    mat4 view = cameraView(in.pos, in.yaw + sw.x, in.pitch + sw.y);
    render::Camera idCam;
    idCam.view = view;
    idCam.proj = baseProj;
    idCam.projNoJitter = baseProj;
    idCam.pos = in.pos;
    idCam.nearZ = nearZ;
    idCam.fovY = fov;
    idCam.preExposure = j.hExp;
    wild.restoreHeadGuess(j.guess);
    wild.buildFrame(in.frameExtra + tMid, in.pos, std::max(1.f, glm::radians(50.f) / fov));
    r.beginFrame();
    r.uploadPoses(wild.palette());
    render::Targets ana;
    ana.create(mw, mh);
    render::RenderOptions aopt = j.opt;
    aopt.shadows = false; aopt.reflection = false; aopt.ssao = false; aopt.particles = false;
    r.renderScene(idCam, ana, env, wild.draws(), aopt);
    std::vector<uint8_t> maskAll(size_t(mw) * mh), maskVis(size_t(mw) * mh);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glClearDepth(0.0);
    glEnable(GL_CULL_FACE);
    r.renderIdMask(idCam, wild.draws(), false, &ana.depth);
    glGetTextureImage(r.idMask.id, 0, GL_RED, GL_UNSIGNED_BYTE, GLsizei(maskAll.size()), maskAll.data());
    r.renderIdMask(idCam, wild.draws(), true, &ana.depth);
    glGetTextureImage(r.idMask.id, 0, GL_RED, GL_UNSIGNED_BYTE, GLsizei(maskVis.size()), maskVis.data());
    std::vector<float> depth(size_t(mw) * mh);
    glGetTextureImage(ana.depth.id, 0, GL_DEPTH_COMPONENT, GL_FLOAT, GLsizei(depth.size() * 4), depth.data());
    j.texBytesPeak = std::max(j.texBytesPeak, gl::Texture::totalBytes - j.texBytesAtStart);

    Photo& ph = j.ph;
    const std::vector<uint8_t>& px = j.px;
    int count = int(wild.animals().size()) + 1;
    std::vector<int> nAll(count, 0), nVis(count, 0);
    for (size_t i = 0; i < maskAll.size(); i++) {
        if (maskAll[i] && maskAll[i] < count) nAll[maskAll[i]]++;
        if (maskVis[i] && maskVis[i] < count) nVis[maskVis[i]]++;
    }
    // Which animal the photograph is "of": the most prominent one in the finished frame (most visible pixels). The camera has no focus
    // target or lock; this only labels the picture for the journal and the scoring.
    int subject = 0;
    {
        int best = 0;
        for (int i = 1; i < count; i++) if (nVis[i] > best) { best = nVis[i]; subject = i; }
    }

    PhotoMeasure m;
    m.cocLimitMm = kCocLimitMm;
    long long hist[256] = {};
    long long clipHi = 0, clipLo = 0;
    for (size_t i = 0; i < px.size(); i += 4) {
        float l = luma8(&px[i]);
        hist[std::min(255, int(l * 255.f))]++;
        if (px[i] >= 252 || px[i + 1] >= 252 || px[i + 2] >= 252) clipHi++;
        if (l < .02f) clipLo++;
    }
    long long maxH = 1;
    for (int i = 2; i < 254; i++) maxH = std::max(maxH, hist[i]);
    for (int i = 0; i < 256; i++) ph.histogram[i] = std::min(1.f, float(hist[i]) / float(maxH));
    m.clipHigh = float(clipHi) / float(W * H);
    m.clipLow = float(clipLo) / float(W * H);

    if (subject > 0) {
        auto* a = wild.byId(subject);
        m.hasSubject = true;
        m.species = a->sp->name;
        m.behaviour = wildlife::behaviourLabel(a->behaviour);
        m.momentValue = wildlife::behaviourMomentValue(a->behaviour);
        ph.subjectSpeciesId = a->sp->id;
        ph.subjectName = a->sp->name;
        float frame = float(mw * mh);
        m.visibleFrac = nVis[subject] / frame;
        m.occlusion = nAll[subject] > 0 ? 1.f - float(nVis[subject]) / float(nAll[subject]) : 1.f;
        // Centroid, edge contact and subject tone.
        double sx = 0, sy = 0;
        double lumSum = 0;
        long long lumN = 0, subjClip = 0;
        const uint8_t id = uint8_t(subject);
        bool edge = false;
        for (int y = 0; y < mh; y++)
            for (int x = 0; x < mw; x++) {
                uint8_t v = maskVis[size_t(y) * mw + x];
                if (maskAll[size_t(y) * mw + x] == id && (x == 0 || y == 0 || x == mw - 1 || y == mh - 1)) edge = true;
                if (v != id) continue;
                sx += x; sy += y;
                int px_x = x * W / mw, px_y = y * H / mh;
                const uint8_t* p = &px[(size_t(px_y) * W + px_x) * 4];
                lumSum += luma8(p);
                lumN++;
                if (p[0] >= 250 && p[1] >= 250 && p[2] >= 250) subjClip++;
            }
        if (lumN > 0) {
            m.cx = float(sx / lumN) / mw;
            m.cy = 1.f - float(sy / lumN) / mh;  // measure from the top of the frame
            m.subjectLuma = float(lumSum / lumN);
            m.subjectClipHigh = float(subjClip) / float(lumN);
        }
        m.croppedByFrame = edge;
        // Head location.
        mat4 vp = baseProj * view;
        vec4 hc = vp * vec4(a->headPos, 1.f);
        if (hc.w > 0.f) {
            vec2 ndc = vec2(hc) / hc.w;
            m.headU = ndc.x * .5f + .5f;
            m.headV = 1.f - (ndc.y * .5f + .5f);
            m.headInFrame = m.headU > 0 && m.headU < 1 && m.headV > 0 && m.headV < 1;
            if (m.headInFrame) {
                int hx = int(m.headU * mw), hy = int((1.f - m.headV) * mh);
                int vis = 0;
                for (int dy = -3; dy <= 3; dy++)
                    for (int dx = -3; dx <= 3; dx++) {
                        int X = std::clamp(hx + dx, 0, mw - 1), Y = std::clamp(hy + dy, 0, mh - 1);
                        if (maskVis[size_t(Y) * mw + X] == id) vis++;
                    }
                m.headVisible = vis > 4;
            }
        }
        m.distanceM = glm::distance(in.pos, a->headPos);
        vec3 toCam = glm::normalize(in.pos - a->headPos);
        m.facing = glm::dot(glm::normalize(a->headFwd), toCam);
        m.cocSubjectMm = cocMm(focal, N, focusM, m.distanceM);
        float blurWorld = glm::length(a->vel) * shutter;
        float frameH = 2.f * m.distanceM * std::tan(fov * .5f);
        m.motionBlurFrac = blurWorld / std::max(frameH, 1e-3f);
        m.subjectMoving = glm::length(a->vel) > .15f;
        m.disturbance = a->dist.level;
        if (a->dist.awareness == wildlife::Awareness::Flee) m.disturbance = 1.f;
        // Background separation: blur of what lies behind the subject, sampled from the scene depth.
        float bgSum = 0; int bgN = 0;
        for (int k = 0; k < 40; k++) {
            float ax = float(k) * 2.399963f, rr = .08f + .02f * k * .3f;
            float U = std::clamp(m.cx + std::cos(ax) * rr, 0.f, 1.f), V = std::clamp(1.f - m.cy + std::sin(ax) * rr, 0.f, 1.f);
            int X = int(U * float(mw - 1)), Y = int(V * float(mh - 1));
            if (maskVis[size_t(Y) * mw + X] != 0) continue;
            float d = depth[size_t(Y) * mw + X];
            float dist = d > 1e-7f ? nearZ / d : 1e5f;
            if (dist > m.distanceM * 1.02f) { bgSum += std::min(cocMm(focal, N, focusM, dist), .8f); bgN++; }
        }
        float bgCoc = bgN ? bgSum / bgN : 0.f;
        m.backgroundSeparation = glm::smoothstep(.08f, .5f, bgCoc);
        m.habitatFrac = 1.f - m.visibleFrac;
    }
    // Camera shake across the exposure, as a fraction of frame height.
    glm::vec2 swayA = rig.swayAt(in.simTime, in.braced), swayB = rig.swayAt(in.simTime + shutter, in.braced);
    m.shakeBlurFrac = glm::length(swayB - swayA) / fov;

    ph.measure = m;
    ph.eval = evaluatePhoto(m);
    ph.lensName = rig.lens().name;
    ph.focal = focal; ph.aperture = N; ph.shutter = shutter; ph.iso = j.iso; ph.wb = rig.s.wbKelvin;
    ph.focusM = focusM; ph.ev = rig.settingsEv(); ph.exposureComp = rig.s.exposureComp;
    ph.focusState = rig.focus;
    ph.sunElevationDeg = env.sunElevationDeg();
    ph.sunAzimuthDeg = env.sunAzimuthDeg();
}

static std::string fmt(const char* f, double a) { char b[96]; std::snprintf(b, sizeof b, f, a); return b; }

// Review texture, metadata, and the PNG on a worker thread (encoding 10 MP takes seconds; the game must not wait for it).
void PhotoCapture::encode(Job& j) {
    Photo& ph = j.ph;
    const int W = j.W, H = j.H;
    ph.texture = std::make_shared<gl::Texture>();
    ph.texture->create2D(GL_RGBA8, W, H, 5);
    glTextureSubImage2D(ph.texture->id, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, j.px.data());
    glGenerateTextureMipmap(ph.texture->id);
    ph.texture->params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);

    // Metadata: only values the camera and the game actually provide.
    const CameraRig& rig = j.rig;
    const char* modeName = rig.s.mode == ExposureMode::Manual ? "Manual" : rig.s.mode == ExposureMode::AperturePriority ? "Aperture priority" : "Shutter priority";
    const char* focusModeName = "Manual (one-shot focus on the reticle, F)";
    char when[40] = "";
    std::time_t now = std::time(nullptr);
    std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
    char light[96];
    std::snprintf(light, sizeof light, "Fixed daylight, sun %.0f deg above the horizon, azimuth %.0f deg", ph.sunElevationDeg, ph.sunAzimuthDeg);
    char pos[96];
    std::snprintf(pos, sizeof pos, "x=%.1f y=%.1f z=%.1f m (x east, -z north)", j.in.pos.x, j.in.pos.y, j.in.pos.z);
    float heading = std::fmod(180.f - glm::degrees(j.in.yaw) + 720.f, 360.f);
    TextEntries meta;
    meta.push_back({"Software", j.in.version.empty() ? "WILDLENS" : j.in.version});
    meta.push_back({"Title", "WILDLENS photograph " + std::to_string(j.number)});
    meta.push_back({"Description", ph.subjectName.empty() ? "Landscape, no animal identified in frame" : ph.subjectName});
    meta.push_back({"Creation Time", when});
    if (!ph.subjectName.empty()) {
        meta.push_back({"Wildlens:Subject", ph.subjectName});
        meta.push_back({"Wildlens:SubjectDistanceM", fmt("%.1f", ph.measure.distanceM)});
    }
    meta.push_back({"Wildlens:Lens", ph.lensName});
    meta.push_back({"Wildlens:FocalLengthMm", fmt("%.0f", ph.focal)});
    meta.push_back({"Wildlens:Aperture", "f/" + fmt("%.1f", ph.aperture)});
    meta.push_back({"Wildlens:ShutterSpeed", shutterLabel(ph.shutter) + " s"});
    meta.push_back({"Wildlens:ISO", fmt("%.0f", ph.iso)});
    meta.push_back({"Wildlens:ExposureCompensationEV", fmt("%+.1f", ph.exposureComp)});
    meta.push_back({"Wildlens:ExposureMode", modeName});
    meta.push_back({"Wildlens:WhiteBalanceK", fmt("%.0f", ph.wb)});
    meta.push_back({"Wildlens:FocusMode", focusModeName});
    meta.push_back({"Wildlens:FocusDistanceM", fmt("%.2f", ph.focusM)});
    meta.push_back({"Wildlens:FocusConfirmed", ph.focusState == FocusState::Locked ? "yes" : "no"});   // F was pressed and the lens had arrived
    if (!j.in.weather.empty()) meta.push_back({"Wildlens:Weather", j.in.weather});
    meta.push_back({"Wildlens:Lighting", light});
    meta.push_back({"Wildlens:WorldPosition", pos});
    meta.push_back({"Wildlens:HeadingDeg", fmt("%.0f", heading)});
    meta.push_back({"Wildlens:Resolution", std::to_string(W) + "x" + std::to_string(H)});
    meta.push_back({"Wildlens:Samples", std::to_string(j.subFrames) + " samples x " + std::to_string(j.tiles) + " tile(s)"});
    meta.push_back({"Wildlens:Score", std::to_string(ph.eval.overall) + "/100, " + std::to_string(ph.eval.stars) + " stars"});
    ph.meta = meta;

    // Unique file name: an earlier photograph with the same number is never overwritten.
    std::error_code ec;
    std::filesystem::create_directories(j.outDir, ec);
    char name[160];
    std::snprintf(name, sizeof name, "/WILDLENS_%04d_%s", j.number, ph.subjectSpeciesId.empty() ? "landscape" : ph.subjectSpeciesId.c_str());
    std::string path = j.outDir + name + ".png";
    for (int k = 2; std::filesystem::exists(path, ec) && k < 1000; k++) path = j.outDir + name + "_" + std::to_string(k) + ".png";
    ph.filePath = path;
    ph.saved = !ec;
    if (!ec) {
        writers_.emplace_back([px = std::move(j.px), path, W, H, meta]() mutable {
            // GL origin is bottom-left; PNG rows start at the top. Alpha is always opaque, so write RGB.
            std::vector<uint8_t> rgb(size_t(W) * H * 3);
            for (int y = 0; y < H; y++) {
                const uint8_t* s = &px[size_t(H - 1 - y) * size_t(W) * 4];
                uint8_t* d = &rgb[size_t(y) * size_t(W) * 3];
                for (int x = 0; x < W; x++) { d[3 * x] = s[4 * x]; d[3 * x + 1] = s[4 * x + 1]; d[3 * x + 2] = s[4 * x + 2]; }
            }
            px.clear(); px.shrink_to_fit();
            int len = 0;
            unsigned char* mem = stbi_write_png_to_mem(rgb.data(), W * 3, W, H, 3, &len);
            if (!mem) { logError("Could not encode photo %s", path.c_str()); return; }
            std::vector<uint8_t> png(mem, mem + len);
            std::free(mem);
            std::vector<uint8_t> out = insertTextChunks(png, meta);
            if (out.empty()) out = std::move(png);
            FILE* f = std::fopen(path.c_str(), "wb");
            if (!f || std::fwrite(out.data(), 1, out.size(), f) != out.size()) logError("Could not write photo %s", path.c_str());
            if (f) std::fclose(f);
        });
    } else {
        logError("Cannot create photo folder %s: %s", j.outDir.c_str(), ec.message().c_str());
    }
    releaseTargets();
    ph.workMs = float(j.workMs);
    ph.captureMs = std::chrono::duration<float, std::milli>(Clock::now() - j.t0).count();
    ph.peakMB = float(double(j.texBytesPeak + j.cpuPeakBytes) / (1024.0 * 1024.0));
    logInfo("Photo %d: %s at %.0fm  %s f/%.1f ISO%.0f %.0fmm focus=%.1fm -> score %d (%d stars); %dx%d, %d tile(s) x %d samples; %.0f ms of work in %.0f ms; peak ~%.0f MB", j.number,
            ph.subjectName.empty() ? "landscape" : ph.subjectName.c_str(), ph.measure.distanceM, shutterLabel(ph.shutter).c_str(), ph.aperture, ph.iso, ph.focal, ph.focusM, ph.eval.overall, ph.eval.stars, W, H, j.tiles,
            j.subFrames, ph.workMs, ph.captureMs, ph.peakMB);
}

bool PhotoCapture::step(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, float budgetMs) {
    if (!job_ || job_->phase == Phase::Done) return true;
    Job& j = *job_;
    const auto start = Clock::now();
    auto ms = [](Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); };
    do {
        const auto u0 = Clock::now();
        switch (j.phase) {
            case Phase::Tiles: renderUnit(r, wild, env, j); break;
            case Phase::Develop: develop(r, j); j.phase = Phase::Analysis; break;
            case Phase::Analysis: analyse(r, wild, env, j); j.phase = Phase::Encode; break;
            case Phase::Encode: encode(j); j.phase = Phase::Done; break;
            case Phase::Done: break;
        }
        glFinish();   // measure the real GPU time of this unit so the next step's budget is honest
        j.lastUnitMs = ms(u0);
        j.workMs += j.lastUnitMs;
        if (j.phase == Phase::Done) break;
    } while (ms(start) + j.lastUnitMs * 1.15 < double(budgetMs));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return j.phase == Phase::Done;
}

Photo PhotoCapture::capture(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number) {
    if (!begin(r, wild, env, rig, in, outDir, number)) return Photo();
    while (!step(r, wild, env, 1e9f)) {}
    return resultReady() ? takeResult() : Photo();
}

}  // namespace wl::photo
