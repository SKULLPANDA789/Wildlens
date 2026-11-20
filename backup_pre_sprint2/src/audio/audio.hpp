// Procedural soundscape: everything is synthesised in the audio callback (wind, rain, water, footsteps, shutter,
// AF confirm, and simple species-like calls). This avoids any recorded-audio rights issue; calls are stylised
// approximations, not recordings of the species.
#pragma once
#include <atomic>
#include <glm/glm.hpp>

namespace wl::audio {

struct SoundState {
    std::atomic<float> wind{.3f}, rain{0.f}, water{0.f}, masterGain{.8f}, rustle{0.f};
};

enum class Oneshot { Shutter, Mirror, AfBeep, Footstep, CallCurlew, CallStag, CallDuck, CallHeron, CallFox, ReviewClick };

class Audio {
public:
    bool init();
    void shutdown();
    SoundState state;
    // pan -1..1, gain 0..1. Lock-free, single-producer single-consumer.
    void play(Oneshot kind, float gain = 1.f, float pan = 0.f);
    bool ok() const { return ok_; }
    void* impl = nullptr;
private:
    bool ok_ = false;
};

}  // namespace wl::audio
