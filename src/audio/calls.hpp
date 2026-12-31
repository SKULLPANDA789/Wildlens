// Wildlife calls: which animal calls when the photographer is near, which recording it uses, and how the recordings are read.
// Pure logic (no device): the scheduler, the species table, the clip list and the WAV reader are unit-tested without a sound card.
//
// A call is triggered by distance: an animal calls only while the photographer is inside its `range`, a calm animal at its own
// pace (every minGap to maxGap seconds, the first soon after the photographer comes within range), and an animal that notices
// the photographer or bolts may call at that moment. Each call picks one of the species' recordings, never the one it used
// last, with a small random change of pitch and loudness so that the same clip is not heard twice the same way.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "engine/rng_scatter.hpp"

namespace wl::audio {

enum class CallKind { Call, Alert, Alarm };   // calm call, "I have noticed you", "I am bolting"
const char* callKindName(CallKind k);

struct ClipInfo {
    std::string id, species;
    CallKind kind = CallKind::Call;
    std::string file;
    float seconds = 0.f, peak = 0.f, rmsDb = 0.f;
};

// Reads assets/audio/clips.csv (written by tools/audio/cook_audio.py). A bad line fails the whole file with a message.
bool parseClipsCsv(const std::string& text, std::vector<ClipInfo>& out, std::string& err);

struct Pcm {
    std::vector<float> samples;   // mono, -1..1
    int rate = 0;
};
// A RIFF/WAVE file of 16-bit PCM, any number of channels (mixed to mono). Rejects anything else.
bool parseWav(const uint8_t* data, size_t size, Pcm& out, std::string* err = nullptr);

struct CallProfile {
    float range = 0.f;           // m: the animal calls on its own only while the photographer is this close
    float audibleRange = 0.f;    // m: the call is silent beyond this
    float minGap = 20.f, maxGap = 50.f;   // s between calm calls
    float alertChance = 0.f;     // chance of calling at the moment it notices the photographer
    float alarmChance = 0.f;     // ... and at the moment it bolts or flushes
    float gainDb = 0.f;          // loudness trim of this species
    float pitchRangeSt = 0.f;    // random pitch change, +- semitones
    float refDist = 4.f;         // metres inside which the call is at full level
    float rolloff = 1.1f;
    bool calls = false;          // false: this species makes no sound the game plays (hind, calf, hare)
};
const CallProfile& callProfileFor(const std::string& speciesId);

// 0 calm, 1 alert (watching or withdrawing), 2 alarm (running, flushed)
struct CallDecision {
    bool call = false;
    CallKind kind = CallKind::Call;
    float pitchSt = 0.f;     // random pitch change for this call
    float gainDb = 0.f;      // random loudness change for this call
    float pick = 0.f;        // 0..1: which of the matching clips to use
};

class CallScheduler {
public:
    CallScheduler() = default;
    CallScheduler(uint64_t seed, const CallProfile& profile) : rng_(seed), profile_(profile) {}
    // One fixed step. `distance` is from the photographer to the animal.
    CallDecision update(float dt, float distance, int mood);
    float untilNextCall() const { return timer_; }
    bool inRange() const { return inRange_; }
private:
    Pcg32 rng_{1};
    CallProfile profile_;
    float timer_ = 0.f, sinceCall_ = 1e9f;
    int prevMood_ = 0;
    bool inRange_ = false;
    CallDecision make(CallKind k);
};

// Chooses a recording of `species` for a call of `kind`: one of that kind if there is one, else any of the species. `pick` is 0..1.
// Never returns `avoid` when another choice exists. Returns an index into `clips`, or -1 if the species has no recording.
int selectClip(const std::vector<ClipInfo>& clips, const std::string& species, CallKind kind, float pick, int avoid);

}  // namespace wl::audio
