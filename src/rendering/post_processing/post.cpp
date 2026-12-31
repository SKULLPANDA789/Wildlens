// TAA → optional live DoF → bloom → composite. Also: reflected-light metering via mip-averaged log luminance.
#include "rendering/renderer/renderer.hpp"

namespace wl::render {

using glm::vec2; using glm::vec3;

void Renderer::postProcess(const Camera& cam, Targets& t, const PostParams& p, GLuint outputFbo, int outW, int outH, GLuint overrideColor) {
    timers.post.begin();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    gl::bindFullscreenVao();
    GLuint current = overrideColor ? overrideColor : t.hdr.id;
    if (p.taa && !overrideColor) {
        int next = 1 - t.historyIdx;
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbHistory[next].id);
        glViewport(0, 0, t.w, t.h);
        pTaa.use();
        pTaa.set("uBlend", t.historyValid ? .1f : 1.f);
        glBindTextureUnit(0, t.hdr.id);
        glBindTextureUnit(1, t.history[t.historyIdx].id);
        glBindTextureUnit(2, t.depth.id);
        gl::drawFullscreen();
        t.historyIdx = next;
        t.historyValid = true;
        current = t.history[next].id;
    } else if (!overrideColor) {
        t.historyValid = false;
    }
    if (p.dof && p.maxCocPx > .5f) {
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbDof.id);
        glViewport(0, 0, t.w, t.h);
        pDof.use();
        pDof.set("uNear", cam.nearZ);
        pDof.set("uFocusM", p.focusM);
        pDof.set("uCocScale", p.cocScale);
        pDof.set("uMaxCoc", p.maxCocPx);
        pDof.set("uPx", vec2(1.f / t.w, 1.f / t.h));
        glBindTextureUnit(0, current);
        glBindTextureUnit(1, t.depth.id);
        gl::drawFullscreen();
        current = t.dofOut.id;
    }
    // Bloom chain.
    pBloom.use();
    GLuint src = current;
    for (size_t i = 0; i < t.bloom.size(); i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbBloom[i].id);
        glViewport(0, 0, t.bloom[i].w, t.bloom[i].h);
        int sw = i == 0 ? t.w : t.bloom[i - 1].w, sh = i == 0 ? t.h : t.bloom[i - 1].h;
        pBloom.set("uTexel", vec2(1.f / sw, 1.f / sh));
        pBloom.set("uMode", 0);
        glBindTextureUnit(0, src);
        gl::drawFullscreen();
        src = t.bloom[i].id;
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    pBloom.set("uMode", 1);
    for (int i = int(t.bloom.size()) - 2; i >= 0; i--) {
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbBloom[i].id);
        glViewport(0, 0, t.bloom[i].w, t.bloom[i].h);
        pBloom.set("uTexel", vec2(.5f / t.bloom[i + 1].w, .5f / t.bloom[i + 1].h));
        glBindTextureUnit(0, t.bloom[i + 1].id);
        gl::drawFullscreen();
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, outputFbo);
    glViewport(0, 0, outW, outH);
    pComposite.use();
    pComposite.set("uWbGains", p.wbGains);
    pComposite.set("uBloomAmount", p.bloom);
    pComposite.set("uGain", p.gain);
    pComposite.set("uNoiseSigma", p.noiseSigma);
    pComposite.set("uSeed", p.seed);
    pComposite.set("uClipWarn", p.clipWarn ? 1.f : 0.f);
    pComposite.set("uTime", p.time);
    pComposite.set("uVignette", p.vignette);
    pComposite.set("uSharpen", p.sharpen);
    glBindTextureUnit(0, current);
    glBindTextureUnit(1, t.bloom[0].id);
    gl::drawFullscreen();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    timers.post.end();
}

void Renderer::updateMeter(Targets& t, float preExposure) {
    // Every few frames: render centre-weighted log luminance, average through mips, read back without stalling.
    if ((meterFrame_++ & 3) != 0) return;
    int i = meterIdx_;
    if (meterFence_[i]) {
        GLenum s = glClientWaitSync(meterFence_[i], 0, 0);
        if (s == GL_ALREADY_SIGNALED || s == GL_CONDITION_SATISFIED) {
            float v[2] = {0, 1};
            glGetNamedBufferSubData(meterPbo[i].id, 0, 8, v);
            if (v[1] > 1e-5f) {
                float avgLog = v[0] / v[1];
                // Reflected-light meter: EV100 = log2(L * 100 / K). K is calibrated to this camera curve, so the average lands at mid-grey.
                meterEv_ = avgLog + 2.0f;
            }
            glDeleteSync(meterFence_[i]);
            meterFence_[i] = nullptr;
        } else {
            return;
        }
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbMeter.id);
    glViewport(0, 0, meterTex.w, meterTex.h);
    pMeter.use();
    pMeter.set("uInvH", 1.f / preExposure);
    glBindTextureUnit(0, t.hdr.id);
    gl::drawFullscreen();
    glGenerateTextureMipmap(meterTex.id);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, meterPbo[i].id);
    glGetTextureImage(meterTex.id, 6, GL_RG, GL_FLOAT, 16, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    meterFence_[i] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    meterIdx_ = (i + 1) % 3;
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

}  // namespace wl::render
