#include "audio/audio.hpp"

#define MA_NO_ENCODING
#define MA_NO_DECODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "audio/spatial.hpp"
#include "core/log.hpp"

namespace wl::audio {

namespace {

constexpr float kRate = 44100.f;

struct Rng {
    uint32_t s = 0x12345;
    float next() { s = s * 1664525u + 1013904223u; return float(int32_t(s)) / 2147483648.f; }
};

struct OnePole {
    float z = 0;
    float lp(float x, float a) { z += a * (x - z); return z; }
};

struct Voice {
    bool active = false;
    Oneshot kind{};
    float t = 0, gain = 1, pan = 0, phase = 0;
    OnePole f1, f2;
};

// A recorded call in flight. The main thread fills the plain fields while `busy` is set and `started` is not, then queues a start
// message; from then on the audio thread owns the voice until it clears `busy`. Position and occlusion are atomics the game updates.
struct ClipVoice {
    std::atomic<bool> busy{false};
    bool started = false;
    int clip = -1;
    float gainLin = 1.f, rate = 1.f, maxDist = 100.f, refDist = 4.f, rolloff = 1.1f;
    bool spatial = true;
    std::atomic<float> x{0.f}, y{0.f}, z{0.f}, occ{0.f};
    std::atomic<unsigned> gen{0};
    double pos = 0.0;
    float curGain = -1.f, curPan = 0.f;
    OnePole lp;
};

struct Queued { int type; Oneshot kind; float gain, pan; int slot; };   // type 0: a synthesised one-shot, 1: start a clip voice

struct Impl {
    ma_device dev{};
    Rng rng;
    OnePole windLo, windHi, rainHi, waterLo, waterHi, rustleF;
    float windMod = 0, windModT = 0, waterT = 0;
    Voice voices[24];
    ClipVoice cv[kClipVoices];
    std::vector<Pcm> pcm;                  // one per clip; written before the device starts, read-only afterwards
    Queued queue[64];
    std::atomic<int> qHead{0}, qTail{0};
    SoundState* st = nullptr;
    float muteG = 1.f;                     // the mute fade, audio thread
    float peakPre = 0.f, peakOut = 0.f, peakCalls = 0.f;
};

float voiceSample(Voice& v, Rng& rng) {
    float t = v.t;
    float s = 0;
    switch (v.kind) {
        case Oneshot::Shutter: {
            // Two sharp mechanical clacks: mirror up and shutter close.
            float a = std::exp(-t * 180.f), b = t > .045f ? std::exp(-(t - .045f) * 110.f) : 0.f;
            s = rng.next() * (a * .9f + b * 1.1f);
            s = v.f1.lp(s, .55f);
            if (t > .22f) v.active = false;
            break;
        }
        case Oneshot::Mirror:
            s = v.f1.lp(rng.next(), .35f) * std::exp(-t * 90.f) * .5f;
            if (t > .1f) v.active = false;
            break;
        case Oneshot::AfBeep: {
            float env = t < .05f ? 1.f : (t > .08f && t < .13f ? 1.f : 0.f);
            s = std::sin(6.2831853f * 2600.f * t) * env * .22f;
            if (t > .14f) v.active = false;
            break;
        }
        case Oneshot::Footstep:
            // Crushed dry vegetation: band-limited noise bursts.
            s = v.f1.lp(rng.next(), .22f) * std::exp(-t * 18.f) * .8f + (rng.next() * std::exp(-t * 60.f)) * .2f;
            if (t > .2f) v.active = false;
            break;
        case Oneshot::CallCurlew: {
            // Rising bubbling whistle.
            float env = std::sin(std::min(1.f, t / 1.1f) * 3.14159f);
            float f = 1500.f + 700.f * std::min(1.f, t / 1.1f) + std::sin(t * 90.f) * 45.f * std::min(1.f, t * 1.5f);
            v.phase += 6.2831853f * f / kRate;
            s = std::sin(v.phase) * env * .25f;
            if (t > 1.2f) v.active = false;
            break;
        }
        case Oneshot::CallStag: {
            // Low, breathy bellow: a harmonic-rich buzz through a rough formant.
            float env = std::min(1.f, t * 2.5f) * std::min(1.f, std::max(0.f, (2.6f - t) * 1.5f));
            float f = 72.f + 26.f * std::sin(std::min(t, 2.6f) * 1.2f);
            v.phase += 6.2831853f * f / kRate;
            float saw = std::sin(v.phase) + .55f * std::sin(v.phase * 2.f) + .32f * std::sin(v.phase * 3.f) + .2f * std::sin(v.phase * 5.f) + .12f * rng.next();
            s = v.f1.lp(saw, .09f) * env * .55f;
            if (t > 2.7f) v.active = false;
            break;
        }
        case Oneshot::CallDuck: {
            float cyc = std::fmod(t, .21f);
            float env = cyc < .12f ? std::exp(-cyc * 16.f) : 0.f;
            v.phase += 6.2831853f * 420.f / kRate;
            s = v.f1.lp(std::sin(v.phase) + .8f * std::sin(v.phase * 2.3f) + .3f * rng.next(), .25f) * env * .3f;
            if (t > .7f) v.active = false;
            break;
        }
        case Oneshot::CallHeron: {
            float env = std::min(1.f, t * 18.f) * std::exp(-t * 3.5f);
            v.phase += 6.2831853f * (480.f - 150.f * t) / kRate;
            s = v.f1.lp(std::sin(v.phase) * 1.2f + rng.next() * .6f, .3f) * env * .4f;
            if (t > .55f) v.active = false;
            break;
        }
        case Oneshot::CallFox: {
            float cyc = std::fmod(t, .42f);
            float env = cyc < .16f ? std::sin(cyc / .16f * 3.14159f) : 0.f;
            v.phase += 6.2831853f * (760.f - cyc * 900.f) / kRate;
            s = (std::sin(v.phase) + .4f * rng.next()) * env * .28f;
            if (t > 1.3f) v.active = false;
            break;
        }
        case Oneshot::ReviewClick:
            s = std::sin(6.2831853f * 1800.f * t) * std::exp(-t * 200.f) * .25f;
            if (t > .04f) v.active = false;
            break;
    }
    v.t += 1.f / kRate;
    return s * v.gain;
}

// Mixes every playing recorded call for `n` frames (n <= 1024) into cl / cr. Called by the audio thread.
void mixClips(Impl& I, int n, float* cl, float* cr) {
    std::fill(cl, cl + n, 0.f);
    std::fill(cr, cr + n, 0.f);
    SoundState& S = *I.st;
    const glm::vec3 L(S.listenerX.load(), S.listenerY.load(), S.listenerZ.load());
    const float yaw = S.listenerYaw.load();
    for (auto& v : I.cv) {
        if (!v.busy.load(std::memory_order_acquire) || !v.started) continue;
        const Pcm& p = I.pcm[size_t(v.clip)];
        const double len = double(p.samples.size());
        float tg = v.gainLin, tp = 0.f, a = .9f;
        if (v.spatial) {
            const glm::vec3 src(v.x.load(), v.y.load(), v.z.load());
            const float d = glm::distance(L, src), occ = v.occ.load();
            tg *= distanceGain(d, v.maxDist, v.refDist, v.rolloff) * occlusionGain(occ);
            tp = panFor(L, yaw, src);
            a = airLowpassCoef(d, occ, kRate);
        }
        if (v.curGain < 0.f) { v.curGain = tg; v.curPan = tp; }
        const float g0 = v.curGain, p0 = v.curPan;
        bool ended = false;
        for (int i = 0; i < n; i++) {
            if (v.pos >= len - 1.0) { ended = true; break; }
            const float k = float(i + 1) / float(n);
            const float g = g0 + (tg - g0) * k;
            float lg, rg;
            panGains(p0 + (tp - p0) * k, lg, rg);
            const size_t i0 = size_t(v.pos);
            const float fr = float(v.pos - double(i0));
            float s = p.samples[i0] + (p.samples[i0 + 1] - p.samples[i0]) * fr;
            s = v.lp.lp(s, a);
            cl[i] += s * g * lg * 1.414f;   // constant-power pan, scaled so that a centred source keeps its level
            cr[i] += s * g * rg * 1.414f;
            v.pos += double(v.rate);
        }
        v.curGain = tg; v.curPan = tp;
        if (ended || v.pos >= len - 1.0) { v.started = false; v.busy.store(false, std::memory_order_release); }
    }
}

// The whole mix. The miniaudio callback and Audio::render both end up here.
void renderMix(Impl* I, float* o, unsigned frames) {
    SoundState& S = *I->st;
    float windAmt = S.wind.load(), rain = S.rain.load(), water = S.water.load(), master = S.masterGain.load(), rustle = S.rustle.load();
    const bool muted = S.muted.load();
    // Drain the trigger queue.
    int head = I->qHead.load(std::memory_order_acquire), tail = I->qTail.load(std::memory_order_relaxed);
    while (tail != head) {
        auto q = I->queue[tail];
        tail = (tail + 1) % 64;
        if (q.type == 1) {
            ClipVoice& v = I->cv[q.slot];
            v.pos = 0.0; v.curGain = -1.f; v.lp.z = 0.f; v.started = true;
            continue;
        }
        for (auto& v : I->voices)
            if (!v.active) {
                v = Voice{};
                v.active = true; v.kind = q.kind; v.gain = q.gain; v.pan = q.pan;
                break;
            }
    }
    I->qTail.store(tail, std::memory_order_release);
    float cl[1024], cr[1024];
    unsigned done = 0;
    while (done < frames) {
        const int n = int(std::min<unsigned>(1024u, frames - done));
        mixClips(*I, n, cl, cr);
        for (int f = 0; f < n; f++) {
            // Wind: two filtered noises with a slowly wandering gust level.
            I->windModT += 1.f / kRate;
            float gust = .6f + .4f * std::sin(I->windModT * .43f) * std::sin(I->windModT * 1.17f + 1.f);
            float nz = I->rng.next();
            float lo = I->windLo.lp(nz, .02f + .02f * gust);
            float hi = I->windHi.lp(nz, .18f) - I->windLo.z;
            float wind = (lo * 1.3f + hi * .09f * gust) * windAmt * (0.25f + gust);
            // Rustle in the grass tracks gusts; player movement also feeds it.
            float rustleN = I->rustleF.lp(I->rng.next(), .45f) * (.03f * windAmt * gust + rustle * .22f);
            // Rain: a hiss with a little low-end.
            float rainS = (I->rng.next() - I->rainHi.lp(I->rng.next(), .1f)) * rain * .12f;
            // Water lapping on the shore: slow amplitude swells of mid noise.
            I->waterT += 1.f / kRate;
            float lap = std::pow(std::max(0.f, std::sin(I->waterT * 1.4f + std::sin(I->waterT * .37f) * 2.f)), 3.f);
            float wS = I->waterLo.lp(I->rng.next(), .06f) * lap * water * .6f;
            float Lm = wind + rustleN + rainS + wS, Rm = wind * .95f + rustleN + rainS * .9f + wS;
            for (auto& v : I->voices) {
                if (!v.active) continue;
                float s = voiceSample(v, I->rng);
                Lm += s * std::min(1.f, 1.f - v.pan);
                Rm += s * std::min(1.f, 1.f + v.pan);
            }
            Lm += cl[f]; Rm += cr[f];
            I->peakCalls = std::max(I->peakCalls, std::max(std::abs(cl[f]), std::abs(cr[f])) * master);
            const float pl = Lm * master, pr = Rm * master;
            // The last stage of the mix, after everything above (ambience, footsteps, shutter, calls): the mute.
            I->muteG = muteGainStep(I->muteG, muted, 1.f / kRate);
            const float ol = std::clamp(pl * I->muteG, -1.f, 1.f), orr = std::clamp(pr * I->muteG, -1.f, 1.f);
            o[(done + unsigned(f)) * 2] = ol;
            o[(done + unsigned(f)) * 2 + 1] = orr;
            I->peakPre = std::max(I->peakPre, std::max(std::abs(pl), std::abs(pr)));
            I->peakOut = std::max(I->peakOut, std::max(std::abs(ol), std::abs(orr)));
        }
        done += unsigned(n);
    }
    S.muteGain.store(I->muteG);
    // Peaks are handed to the reader with a max against what it has not collected yet.
    float cur = S.peakBeforeMute.load();
    if (I->peakPre > cur) S.peakBeforeMute.store(I->peakPre);
    cur = S.peakOut.load();
    if (I->peakOut > cur) S.peakOut.store(I->peakOut);
    cur = S.peakCalls.load();
    if (I->peakCalls > cur) S.peakCalls.store(I->peakCalls);
    I->peakPre = I->peakOut = I->peakCalls = 0.f;
}

void deviceCallback(ma_device* d, void* out, const void*, ma_uint32 frames) {
    renderMix(static_cast<Impl*>(d->pUserData), static_cast<float*>(out), frames);
}

}  // namespace

bool Audio::loadClips(const std::string& dir) {
    auto* I = static_cast<Impl*>(impl);
    clips_.clear();
    I->pcm.clear();
    if (dir.empty()) return false;
    std::ifstream f(dir + "/clips.csv");
    if (!f) { logInfo("Audio: no wildlife clips (%s/clips.csv missing)", dir.c_str()); return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string err;
    if (!parseClipsCsv(ss.str(), clips_, err)) { logError("Audio: clips.csv: %s", err.c_str()); clips_.clear(); return false; }
    I->pcm.resize(clips_.size());
    size_t bytes = 0;
    int bad = 0;
    for (size_t i = 0; i < clips_.size(); i++) {
        std::ifstream w(dir + "/" + clips_[i].file, std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(w)), std::istreambuf_iterator<char>());
        std::string e;
        if (data.empty() || !parseWav(data.data(), data.size(), I->pcm[i], &e)) { logError("Audio: clip %s: %s", clips_[i].file.c_str(), data.empty() ? "cannot read" : e.c_str()); I->pcm[i] = Pcm{}; bad++; continue; }
        bytes += I->pcm[i].samples.size() * 4;
    }
    logInfo("Audio: %zu wildlife clips loaded (%.1f MB as float), %d unreadable", clips_.size(), double(bytes) / 1e6, bad);
    return bad == 0;
}

bool Audio::start(const std::string& clipDir, bool device) {
    auto* I = new Impl();
    I->st = &state;
    impl = I;
    loadClips(clipDir);
    if (!device) { offline_ = true; logInfo("Audio: silent offline mixer (no playback device requested)"); return true; }
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 44100;
    cfg.dataCallback = deviceCallback;
    cfg.pUserData = I;
    if (ma_device_init(nullptr, &cfg, &I->dev) != MA_SUCCESS || ma_device_start(&I->dev) != MA_SUCCESS) {
        logInfo("Audio device unavailable; continuing without sound.");
        offline_ = true;   // the mixer still runs (silently), so calls, mute and the verification behave the same
        return false;
    }
    ok_ = true;
    logInfo("Audio: playback device started (%u Hz, %u channels)", unsigned(I->dev.sampleRate), unsigned(I->dev.playback.channels));
    return true;
}

bool Audio::init(const std::string& clipDir) { return start(clipDir, true); }
bool Audio::initOffline(const std::string& clipDir) { return start(clipDir, false); }

void Audio::shutdown() {
    auto* I = static_cast<Impl*>(impl);
    if (!I) return;
    if (ok_) ma_device_uninit(&I->dev);
    delete I;
    impl = nullptr;
    ok_ = false;
    offline_ = false;
}

void Audio::play(Oneshot kind, float gain, float pan) {
    auto* I = static_cast<Impl*>(impl);
    if (!I || !active()) return;
    int head = I->qHead.load(std::memory_order_relaxed), next = (head + 1) % 64;
    if (next == I->qTail.load(std::memory_order_acquire)) return;
    I->queue[head] = {0, kind, gain, pan, 0};
    I->qHead.store(next, std::memory_order_release);
}

int Audio::findClip(const std::string& id) const {
    for (size_t i = 0; i < clips_.size(); i++) if (clips_[i].id == id) return int(i);
    return -1;
}

ClipHandle Audio::playClip(const ClipPlay& p) {
    auto* I = static_cast<Impl*>(impl);
    if (!I || !active() || p.clip < 0 || p.clip >= int(I->pcm.size()) || I->pcm[size_t(p.clip)].samples.size() < 4) return {};
    int slot = -1;
    for (int i = 0; i < kClipVoices && slot < 0; i++) {
        bool expect = false;
        if (I->cv[i].busy.compare_exchange_strong(expect, true, std::memory_order_acq_rel)) slot = i;
    }
    if (slot < 0) return {};
    ClipVoice& v = I->cv[slot];
    v.clip = p.clip;
    v.gainLin = dbToGain(p.gainDb);
    v.rate = float(I->pcm[size_t(p.clip)].rate) / kRate * semitonesToRate(p.pitchSt);
    v.maxDist = p.maxDist; v.refDist = p.refDist; v.rolloff = p.rolloff; v.spatial = p.spatial;
    v.x.store(p.pos.x); v.y.store(p.pos.y); v.z.store(p.pos.z); v.occ.store(p.occlusion);
    const unsigned gen = v.gen.fetch_add(1) + 1;
    int head = I->qHead.load(std::memory_order_relaxed), next = (head + 1) % 64;
    if (next == I->qTail.load(std::memory_order_acquire)) { v.busy.store(false); return {}; }
    I->queue[head] = {1, Oneshot::Shutter, 0.f, 0.f, slot};
    I->qHead.store(next, std::memory_order_release);
    return {slot, gen};
}

void Audio::moveClip(ClipHandle h, glm::vec3 pos, float occlusion) {
    auto* I = static_cast<Impl*>(impl);
    if (!I || !h.valid()) return;
    ClipVoice& v = I->cv[h.slot];
    if (v.gen.load() != h.gen || !v.busy.load()) return;
    v.x.store(pos.x); v.y.store(pos.y); v.z.store(pos.z); v.occ.store(occlusion);
}

bool Audio::clipPlaying(ClipHandle h) const {
    auto* I = static_cast<Impl*>(impl);
    return I && h.valid() && I->cv[h.slot].gen.load() == h.gen && I->cv[h.slot].busy.load();
}

int Audio::activeClipVoices() const {
    auto* I = static_cast<Impl*>(impl);
    int n = 0;
    if (I) for (auto& v : I->cv) n += v.busy.load() ? 1 : 0;
    return n;
}

void Audio::setListener(glm::vec3 pos, float yaw) {
    state.listenerX.store(pos.x); state.listenerY.store(pos.y); state.listenerZ.store(pos.z); state.listenerYaw.store(yaw);
}

void Audio::readPeaks(float& beforeMute, float& out) {
    beforeMute = state.peakBeforeMute.exchange(0.f);
    out = state.peakOut.exchange(0.f);
}

void Audio::render(float* out, unsigned frames) {
    auto* I = static_cast<Impl*>(impl);
    if (!I) { std::fill(out, out + size_t(frames) * 2, 0.f); return; }
    renderMix(I, out, frames);
}

void Audio::pump(float dt) {
    auto* I = static_cast<Impl*>(impl);
    if (!I || ok_) return;   // with a device the device pulls the mix itself
    pumpFrames_ += double(std::min(dt, 1.f)) * double(kRate);
    static thread_local std::vector<float> scratch(2048 * 2);
    while (pumpFrames_ >= 1.0) {
        const unsigned n = unsigned(std::min(pumpFrames_, 2048.0));
        renderMix(I, scratch.data(), n);
        pumpFrames_ -= double(n);
    }
}

}  // namespace wl::audio
