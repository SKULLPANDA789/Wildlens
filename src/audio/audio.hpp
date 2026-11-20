// The soundscape. Wind, rain, water, footsteps, the shutter and the focus-confirm beep are synthesised in the audio callback; the calls of
// the wildlife are recordings (assets/audio, see CREDITS.md there), played from the animal's position with distance loudness,
// stereo placement and air filtering. Every sound passes the same last stage, the mute, so muting silences all of it.
#pragma once
#include <atomic>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "audio/calls.hpp"

namespace wl::audio {

struct SoundState {
    std::atomic<float> wind{.3f}, rain{0.f}, water{0.f}, masterGain{.8f}, rustle{0.f};
    // Mute (K, the speaker button): the target; the mix fades to it in kMuteFadeSeconds. `muteGain` is where the fade has got to.
    std::atomic<bool> muted{false};
    std::atomic<float> muteGain{1.f};
    // The listener (the photographer's eye), set every frame by the game.
    std::atomic<float> listenerX{0.f}, listenerY{0.f}, listenerZ{0.f}, listenerYaw{0.f};
    // Highest sample the mixer wrote since it was last read, before and after the mute stage (readPeaks). Verification aid.
    std::atomic<float> peakBeforeMute{0.f}, peakOut{0.f};
    // The same for the recorded calls alone (after distance, occlusion and master gain; without wind, water, footsteps): readCallPeak.
    std::atomic<float> peakCalls{0.f};
};

enum class Oneshot { Shutter, Mirror, AfBeep, Footstep, CallCurlew, CallStag, CallDuck, CallHeron, CallFox, ReviewClick };

constexpr int kClipVoices = 12;

struct ClipHandle {
    int slot = -1;
    unsigned gen = 0;
    bool valid() const { return slot >= 0; }
};

struct ClipPlay {
    int clip = -1;               // index into Audio::clips()
    glm::vec3 pos{0};            // where it sounds from (world metres)
    bool spatial = true;         // false: played at the listener, unattenuated (interface sounds)
    float gainDb = 0.f;
    float pitchSt = 0.f;
    float maxDist = 200.f, refDist = 4.f, rolloff = 1.1f;
    float occlusion = 0.f;       // 0 clear .. 1 behind terrain
};

class Audio {
public:
    // Loads the clips from `clipDir` (a folder holding clips.csv and the WAV files; empty = none), then starts the playback device.
    // If there is no device the mixer still runs silently, driven by pump(), so the game logic and the tests behave the same.
    bool init(const std::string& clipDir = "");
    // No device at all: the caller pulls the mix with render() or pump().
    bool initOffline(const std::string& clipDir = "");
    void shutdown();
    SoundState state;
    // pan -1..1, gain 0..1. Lock-free, single-producer single-consumer.
    void play(Oneshot kind, float gain = 1.f, float pan = 0.f);

    // --- recorded wildlife calls ---
    const std::vector<ClipInfo>& clips() const { return clips_; }
    int findClip(const std::string& id) const;
    ClipHandle playClip(const ClipPlay& p);                          // invalid handle if the clip is missing or all voices are busy
    void moveClip(ClipHandle h, glm::vec3 pos, float occlusion);     // follow a moving animal while its call plays
    bool clipPlaying(ClipHandle h) const;
    int activeClipVoices() const;
    void setListener(glm::vec3 pos, float yaw);

    // --- mute ---
    void setMuted(bool m) { state.muted.store(m); }
    bool muted() const { return state.muted.load(); }
    bool toggleMute() { bool m = !state.muted.load(); state.muted.store(m); return m; }

    // Peaks since the last call (then reset): the mix before the mute stage and what was actually output.
    void readPeaks(float& beforeMute, float& out);
    float readCallPeak() { return state.peakCalls.exchange(0.f); }
    // The mixer's whole output for `frames` stereo frames (44.1 kHz, interleaved). The device callback calls this; offline use too.
    void render(float* out, unsigned frames);
    // Offline or device-less: renders `dt` seconds (and discards them), so voices advance and the peaks update.
    void pump(float dt);

    bool ok() const { return ok_; }            // a playback device is running
    bool active() const { return ok_ || offline_; }
    bool offline() const { return offline_; }
    void* impl = nullptr;

private:
    bool start(const std::string& clipDir, bool device);
    bool loadClips(const std::string& dir);
    std::vector<ClipInfo> clips_;
    bool ok_ = false, offline_ = false;
    double pumpFrames_ = 0;
};

}  // namespace wl::audio
