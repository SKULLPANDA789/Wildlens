#include "photo/capture.hpp"

#include <stb_image_write.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <thread>

#include "core/log.hpp"

namespace wl::photo {

using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;

static constexpr int kPhotoW = 1800, kPhotoH = 1200;

bool PhotoCapture::init(render::Renderer&) {
    t_.create(kPhotoW, kPhotoH);
    accum.create2D(GL_RGBA32F, kPhotoW, kPhotoH);
    accum.params(GL_LINEAR, GL_LINEAR);
    fbAccum.create(); fbAccum.color(0, accum);
    finalTex.create2D(GL_RGBA8, kPhotoW, kPhotoH);
    fbFinal.create(); fbFinal.color(0, finalTex); fbFinal.check("photoFinal");
    return pAccum.load("fullscreen.vert", "accum.frag");
}

static mat4 cameraView(vec3 pos, float yaw, float pitch) {
    vec3 f(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    return glm::lookAtRH(pos, pos + f, vec3(0, 1, 0));
}

static float luma8(const uint8_t* p) { return (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255.f; }

Photo PhotoCapture::capture(render::Renderer& r, wildlife::Wildlife& wild, world::Environment& env, const CameraRig& rig, const CaptureInput& in, const std::string& outDir, int number) {
    auto t0 = std::chrono::steady_clock::now();
    Photo ph;
    ph.number = number;
    const float focal = rig.s.focal, N = rig.aperture(), shutter = rig.shutter(), iso = rig.iso(), focusM = rig.focusM;
    float H = rig.preExposure();
    float fov = rig.fovY(), aspect = float(kPhotoW) / kPhotoH;
    float D = apertureDiameterM(focal, N);
    float nearZ = .12f;

    mat4 baseProj = render::reversedInfinitePerspective(fov, aspect, nearZ);
    const int subFrames = in.subFrames;
    const float clearC[4] = {0, 0, 0, 0};
    glClearNamedFramebufferfv(fbAccum.id, GL_COLOR, 0, clearC);

    render::RenderOptions opt;
    opt.quality = 2;
    opt.lensCascades = true;
    opt.grassClearRadius = 3.6f;
    opt.focusM = focusM;
    opt.particles = true;

    const double golden = 2.399963229728653;
    const vec2 r2(0.7548776662f, 0.5698402910f);
    vec2 tSeq(0.5f);
    for (int i = 0; i < subFrames; i++) {
        float u = (float(i) + .5f) / float(subFrames);
        // Vogel spiral covers the aperture evenly; time uses an independent low-discrepancy order.
        float rad = std::sqrt(u) * .5f * D;
        float ang = float(double(i) * golden);
        vec2 lens(std::cos(ang) * rad, std::sin(ang) * rad);
        tSeq = glm::fract(tSeq + r2);
        float t = tSeq.x * shutter;
        vec2 jitter = (glm::fract(vec2(.5f) + r2 * float(i + 1)) - .5f);

        glm::vec2 sw = rig.swayAt(in.simTime + t, in.braced);
        mat4 view = cameraView(in.pos, in.yaw + sw.x, in.pitch + sw.y);
        // Move the pinhole across the lens in camera space, shear so that the focus plane stays registered.
        mat4 lensView = glm::translate(mat4(1.f), vec3(-lens.x, -lens.y, 0.f)) * view;
        mat4 proj = baseProj;
        proj[2][0] = -proj[0][0] * lens.x / focusM + jitter.x * 2.f / kPhotoW;
        proj[2][1] = -proj[1][1] * lens.y / focusM + jitter.y * 2.f / kPhotoH;

        render::Camera cam;
        cam.view = lensView;
        cam.proj = proj;
        cam.projNoJitter = baseProj;
        cam.pos = vec3(glm::inverse(lensView)[3]);
        cam.nearZ = nearZ;
        cam.fovY = fov;
        cam.preExposure = H;
        cam.frameIndex = float(i);
        cam.prevViewProj = proj * lensView;

        wild.buildFrame(in.frameExtra + t, in.pos, std::max(1.f, glm::radians(50.f) / fov));
        r.beginFrame();
        r.uploadPoses(wild.palette());
        opt.shadows = i == 0 || (i % 8) == 0;
        opt.reflection = i == 0;
        opt.ssao = true;
        opt.shutterTimeOffset = t;
        r.renderScene(cam, t_, env, wild.draws(), opt);

        // Accumulate.
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbAccum.id);
        glViewport(0, 0, kPhotoW, kPhotoH);
        pAccum.use();
        pAccum.set("uScale", 1.f);
        glBindTextureUnit(0, t_.hdr.id);
        gl::drawFullscreen();
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }

    // --- develop: normalise into the HDR target, then the normal post chain with sensor noise and WB.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, t_.fbHdr.id);
    glViewport(0, 0, kPhotoW, kPhotoH);
    pAccum.use();
    pAccum.set("uScale", 1.f / float(subFrames));
    glBindTextureUnit(0, accum.id);
    gl::drawFullscreen();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);

    render::Camera devCam;
    devCam.nearZ = nearZ;
    render::Renderer::PostParams pp;
    pp.taa = false;
    pp.dof = false;
    pp.wbGains = whiteBalanceGains(rig.s.wbKelvin);
    pp.noiseSigma = noiseSigma(iso);
    pp.seed = float(number) * 13.7f;
    pp.bloom = .03f;
    pp.vignette = .07f;
    r.postProcess(devCam, t_, pp, fbFinal.id, kPhotoW, kPhotoH);

    // --- read back the developed image ---
    std::vector<uint8_t> px(size_t(kPhotoW) * kPhotoH * 4);
    glGetTextureImage(finalTex.id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(px.size()), px.data());

    // Keep a texture for review (own copy, with mips).
    ph.texture = std::make_shared<gl::Texture>();
    ph.texture->create2D(GL_RGBA8, kPhotoW, kPhotoH, 5);
    glTextureSubImage2D(ph.texture->id, 0, 0, 0, kPhotoW, kPhotoH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateTextureMipmap(ph.texture->id);
    ph.texture->params(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
    ph.width = kPhotoW; ph.height = kPhotoH;

    // --- analysis: subject masks at mid-exposure ---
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
    idCam.preExposure = H;
    wild.buildFrame(in.frameExtra + tMid, in.pos, std::max(1.f, glm::radians(50.f) / fov));
    r.beginFrame();
    r.uploadPoses(wild.palette());
    r.setUbo(idCam, nullptr, vec4(1.f), env, vec4(0, 0, 0, 1), aspect, 960, 640, tMid);
    const int mw = 960, mh = 640;
    std::vector<uint8_t> maskAll(size_t(mw) * mh), maskVis(size_t(mw) * mh);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glClearDepth(0.0);
    glEnable(GL_CULL_FACE);
    r.renderIdMask(idCam, wild.draws(), false, &t_.depth);
    glGetTextureImage(r.idMask.id, 0, GL_RED, GL_UNSIGNED_BYTE, GLsizei(maskAll.size()), maskAll.data());
    r.renderIdMask(idCam, wild.draws(), true, &t_.depth);
    glGetTextureImage(r.idMask.id, 0, GL_RED, GL_UNSIGNED_BYTE, GLsizei(maskVis.size()), maskVis.data());

    int count = int(wild.animals().size()) + 1;
    std::vector<int> nAll(count, 0), nVis(count, 0);
    for (size_t i = 0; i < maskAll.size(); i++) {
        if (maskAll[i] && maskAll[i] < count) nAll[maskAll[i]]++;
        if (maskVis[i] && maskVis[i] < count) nVis[maskVis[i]]++;
    }
    int subject = 0;
    if (rig.focusSubject > 0 && rig.focusSubject < count && nVis[rig.focusSubject] > 8) subject = rig.focusSubject;
    else {
        // Fall back to whichever animal is the most prominent in the frame, nearest the focus plane on ties.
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
    m.clipHigh = float(clipHi) / float(kPhotoW * kPhotoH);
    m.clipLow = float(clipLo) / float(kPhotoW * kPhotoH);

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
                int px_x = x * kPhotoW / mw, px_y = y * kPhotoH / mh;
                const uint8_t* p = &px[(size_t(px_y) * kPhotoW + px_x) * 4];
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
        std::vector<float> depth(size_t(kPhotoW) * kPhotoH);
        glGetTextureImage(t_.depth.id, 0, GL_DEPTH_COMPONENT, GL_FLOAT, GLsizei(depth.size() * 4), depth.data());
        float bgSum = 0; int bgN = 0;
        for (int k = 0; k < 40; k++) {
            float ax = float(k) * 2.399963f, rr = .08f + .02f * k * .3f;
            float U = std::clamp(m.cx + std::cos(ax) * rr, 0.f, 1.f), V = std::clamp(1.f - m.cy + std::sin(ax) * rr, 0.f, 1.f);
            int X = int(U * (kPhotoW - 1)), Y = int(V * (kPhotoH - 1));
            if (maskVis[size_t(Y * mh / kPhotoH) * mw + X * mw / kPhotoW] != 0) continue;
            float d = depth[size_t(Y) * kPhotoW + X];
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
    ph.focal = focal; ph.aperture = N; ph.shutter = shutter; ph.iso = iso; ph.wb = rig.s.wbKelvin;
    ph.focusM = focusM; ph.ev = rig.settingsEv(); ph.exposureComp = rig.s.exposureComp;
    ph.focusState = rig.focus;
    ph.captureTime = in.simTime;
    ph.gameHour = env.hour;

    // --- save to disk on a worker thread so the shutter never stalls on PNG encoding ---
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    char name[128];
    std::snprintf(name, sizeof name, "/WILDLENS_%04d_%s.png", number, ph.subjectSpeciesId.empty() ? "landscape" : ph.subjectSpeciesId.c_str());
    ph.filePath = outDir + name;
    ph.saved = !ec;
    if (!ec) {
        std::thread([px = std::move(px), path = ph.filePath]() mutable {
            // GL origin is bottom-left; PNG rows start at the top.
            std::vector<uint8_t> flipped(px.size());
            size_t row = size_t(kPhotoW) * 4;
            for (int y = 0; y < kPhotoH; y++) memcpy(&flipped[size_t(y) * row], &px[size_t(kPhotoH - 1 - y) * row], row);
            for (size_t i = 3; i < flipped.size(); i += 4) flipped[i] = 255;
            if (!stbi_write_png(path.c_str(), kPhotoW, kPhotoH, 4, flipped.data(), int(row))) logError("Could not write photo %s", path.c_str());
        }).detach();
    } else {
        logError("Cannot create photo folder %s: %s", outDir.c_str(), ec.message().c_str());
    }
    ph.captureMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    logInfo("Photo %d: %s at %.0fm  %s f/%.1f ISO%.0f %.0fmm focus=%.1fm -> score %d (%d stars), %d subframes in %.0f ms", number, ph.subjectName.empty() ? "landscape" : ph.subjectName.c_str(), m.distanceM,
            shutterLabel(shutter).c_str(), N, iso, focal, focusM, ph.eval.overall, ph.eval.stars, subFrames, ph.captureMs);
    return ph;
}

}  // namespace wl::photo
