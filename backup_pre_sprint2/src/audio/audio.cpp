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

struct Queued { Oneshot kind; float gain, pan; };

struct Impl {
    ma_device dev{};
    Rng rng;
    OnePole windLo, windHi, rainHi, waterLo, waterHi, rustleF;
    float windMod = 0, windModT = 0, waterT = 0;
    Voice voices[24];
    Queued queue[64];
    std::atomic<int> qHead{0}, qTail{0};
    SoundState* st = nullptr;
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

void callback(ma_device* d, void* out, const void*, ma_uint32 frames) {
    Impl* I = static_cast<Impl*>(d->pUserData);
    float* o = static_cast<float*>(out);
    SoundState& S = *I->st;
    float windAmt = S.wind.load(), rain = S.rain.load(), water = S.water.load(), master = S.masterGain.load(), rustle = S.rustle.load();
    // Drain the trigger queue.
    int head = I->qHead.load(std::memory_order_acquire), tail = I->qTail.load(std::memory_order_relaxed);
    while (tail != head) {
        auto q = I->queue[tail];
        tail = (tail + 1) % 64;
        for (auto& v : I->voices)
            if (!v.active) {
                v = Voice{};
                v.active = true; v.kind = q.kind; v.gain = q.gain; v.pan = q.pan;
                break;
            }
    }
    I->qTail.store(tail, std::memory_order_release);
    for (ma_uint32 f = 0; f < frames; f++) {
        // Wind: two filtered noises with a slowly wandering gust level.
        I->windModT += 1.f / kRate;
        float gust = .6f + .4f * std::sin(I->windModT * .43f) * std::sin(I->windModT * 1.17f + 1.f);
        float n = I->rng.next();
        float lo = I->windLo.lp(n, .02f + .02f * gust);
        float hi = I->windHi.lp(n, .18f) - I->windLo.z;
        float wind = (lo * 1.3f + hi * .09f * gust) * windAmt * (0.25f + gust);
        // Rustle in the grass tracks gusts; player movement also feeds it.
        float rustleN = I->rustleF.lp(I->rng.next(), .45f) * (.03f * windAmt * gust + rustle * .22f);
        // Rain: a hiss with a little low-end.
        float rainS = (I->rng.next() - I->rainHi.lp(I->rng.next(), .1f)) * rain * .12f;
        // Water lapping on the shore: slow amplitude swells of mid noise.
        I->waterT += 1.f / kRate;
        float lap = std::pow(std::max(0.f, std::sin(I->waterT * 1.4f + std::sin(I->waterT * .37f) * 2.f)), 3.f);
        float wS = I->waterLo.lp(I->rng.next(), .06f) * lap * water * .6f;
        float L = wind + rustleN + rainS + wS, R = wind * .95f + rustleN + rainS * .9f + wS;
        for (auto& v : I->voices) {
            if (!v.active) continue;
            float s = voiceSample(v, I->rng);
            L += s * std::min(1.f, 1.f - v.pan);
            R += s * std::min(1.f, 1.f + v.pan);
        }
        o[f * 2] = std::clamp(L * master, -1.f, 1.f);
        o[f * 2 + 1] = std::clamp(R * master, -1.f, 1.f);
    }
}

}  // namespace

bool Audio::init() {
    auto* I = new Impl();
    I->st = &state;
    impl = I;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 44100;
    cfg.dataCallback = callback;
    cfg.pUserData = I;
    if (ma_device_init(nullptr, &cfg, &I->dev) != MA_SUCCESS || ma_device_start(&I->dev) != MA_SUCCESS) {
        logInfo("Audio device unavailable; continuing without sound.");
        return false;
    }
    ok_ = true;
    return true;
}

void Audio::shutdown() {
    auto* I = static_cast<Impl*>(impl);
    if (!I) return;
    if (ok_) ma_device_uninit(&I->dev);
    delete I;
    impl = nullptr;
    ok_ = false;
}

void Audio::play(Oneshot kind, float gain, float pan) {
    auto* I = static_cast<Impl*>(impl);
    if (!I || !ok_) return;
    int head = I->qHead.load(std::memory_order_relaxed), next = (head + 1) % 64;
    if (next == I->qTail.load(std::memory_order_acquire)) return;
    I->queue[head] = {kind, gain, pan};
    I->qHead.store(next, std::memory_order_release);
}

}  // namespace wl::audio
