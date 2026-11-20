#include "audio/calls.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace wl::audio {

const char* callKindName(CallKind k) {
    switch (k) {
        case CallKind::Call: return "call";
        case CallKind::Alert: return "alert";
        case CallKind::Alarm: return "alarm";
    }
    return "";
}

static std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> f;
    std::string cur;
    for (char c : line) {
        if (c == ',') { f.push_back(cur); cur.clear(); }
        else if (c != '\r') cur.push_back(c);
    }
    f.push_back(cur);
    return f;
}

bool parseClipsCsv(const std::string& text, std::vector<ClipInfo>& out, std::string& err) {
    std::istringstream in(text);
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        if (n == 1 || line.empty() || line[0] == '#') continue;
        auto f = splitCsv(line);
        if (f.size() != 7) { err = "line " + std::to_string(n) + ": expected 7 fields"; return false; }
        ClipInfo c;
        c.id = f[0]; c.species = f[1]; c.file = f[3];
        if (f[2] == "call") c.kind = CallKind::Call;
        else if (f[2] == "alert") c.kind = CallKind::Alert;
        else if (f[2] == "alarm") c.kind = CallKind::Alarm;
        else { err = "line " + std::to_string(n) + ": unknown kind " + f[2]; return false; }
        char* e1 = nullptr; char* e2 = nullptr; char* e3 = nullptr;
        c.seconds = std::strtof(f[4].c_str(), &e1);
        c.peak = std::strtof(f[5].c_str(), &e2);
        c.rmsDb = std::strtof(f[6].c_str(), &e3);
        if (c.id.empty() || c.species.empty() || c.file.empty() || *e1 || *e2 || *e3 || c.seconds <= 0.f) { err = "line " + std::to_string(n) + ": bad field"; return false; }
        out.push_back(c);
    }
    if (out.empty()) { err = "no clips"; return false; }
    return true;
}

static uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
static uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

bool parseWav(const uint8_t* d, size_t size, Pcm& out, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    if (size < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) return fail("not a RIFF/WAVE file");
    size_t p = 12;
    int channels = 0, bits = 0, fmtTag = 0;
    uint32_t rate = 0;
    const uint8_t* data = nullptr;
    size_t dataSize = 0;
    while (p + 8 <= size) {
        uint32_t len = rd32(d + p + 4);
        const uint8_t* body = d + p + 8;
        if (p + 8 + len > size) len = uint32_t(size - p - 8);   // a truncated last chunk: use what is there
        if (std::memcmp(d + p, "fmt ", 4) == 0 && len >= 16) {
            fmtTag = rd16(body); channels = rd16(body + 2); rate = rd32(body + 4); bits = rd16(body + 14);
        } else if (std::memcmp(d + p, "data", 4) == 0) {
            data = body; dataSize = len;
        }
        p += 8 + size_t(len) + (len & 1u);
    }
    if (fmtTag != 1) return fail("not PCM");
    if (bits != 16) return fail("not 16-bit");
    if (channels < 1 || channels > 2) return fail("not mono or stereo");
    if (!data || dataSize < size_t(channels) * 2) return fail("no samples");
    if (rate < 8000 || rate > 192000) return fail("odd sample rate");
    const size_t frames = dataSize / (size_t(channels) * 2);
    out.rate = int(rate);
    out.samples.resize(frames);
    for (size_t i = 0; i < frames; i++) {
        float s = 0.f;
        for (int c = 0; c < channels; c++) s += float(int16_t(rd16(data + (i * size_t(channels) + size_t(c)) * 2))) / 32768.f;
        out.samples[i] = s / float(channels);
    }
    return true;
}

// range, audible range, min gap, max gap, alert chance, alarm chance, gain dB, pitch +-, reference distance, rolloff, calls
// Gameplay tuning: how readily each animal is heard, not field measurements.
const CallProfile& callProfileFor(const std::string& id) {
    static const CallProfile none{};
    static const CallProfile stag{150.f, 330.f, 16.f, 38.f, .55f, 0.f, 0.f, 1.2f, 6.f, 1.0f, true};          // the autumn rut: roars carry across the glen
    static const CallProfile fox{95.f, 170.f, 22.f, 50.f, .8f, .5f, -1.f, 1.f, 3.f, 1.25f, true};
    static const CallProfile heron{110.f, 220.f, 30.f, 70.f, .0f, 1.f, 0.f, 1.f, 4.f, 1.15f, true};            // a harsh call as it takes off
    static const CallProfile mallard{105.f, 190.f, 9.f, 22.f, .55f, 1.f, -2.f, 1.2f, 3.f, 1.2f, true};
    static const CallProfile ptarmigan{70.f, 130.f, 28.f, 62.f, .0f, 1.f, -1.f, .8f, 3.f, 1.3f, true};
    static const CallProfile elephant{170.f, 380.f, 24.f, 60.f, .7f, .8f, 1.5f, 1.f, 8.f, .9f, true};         // deep, far-carrying
    static const CallProfile lion{210.f, 460.f, 40.f, 110.f, .35f, .7f, 2.f, 1.f, 8.f, .85f, true};           // a roar is heard for kilometres
    static const CallProfile zebra{135.f, 260.f, 11.f, 30.f, .6f, 1.f, 0.f, 1.5f, 5.f, 1.05f, true};
    if (id == "RedDeerStag") return stag;
    if (id == "Fox") return fox;
    if (id == "Heron") return heron;
    if (id == "Mallard") return mallard;
    if (id == "Ptarmigan") return ptarmigan;
    if (id == "Elephant") return elephant;
    if (id == "Lion") return lion;
    if (id == "Zebra") return zebra;
    return none;   // hind, calf, hare: no recording of their calls was available
}

CallDecision CallScheduler::make(CallKind k) {
    CallDecision d;
    d.call = true;
    d.kind = k;
    d.pitchSt = rng_.range(-profile_.pitchRangeSt, profile_.pitchRangeSt);
    d.gainDb = rng_.range(-1.5f, 1.5f);
    d.pick = rng_.uniform();
    sinceCall_ = 0.f;
    return d;
}

CallDecision CallScheduler::update(float dt, float distance, int mood) {
    CallDecision none;
    sinceCall_ += dt;
    if (!profile_.calls) return none;
    const bool audible = distance < profile_.audibleRange;
    const int prev = prevMood_;
    prevMood_ = mood;
    // The moment it notices the photographer or bolts: it may call, but not twice in quick succession.
    if (mood > prev && audible) {
        if (mood == 1 && rng_.uniform() < profile_.alertChance && sinceCall_ > 6.f) return make(CallKind::Alert);
        if (mood == 2 && rng_.uniform() < profile_.alarmChance && sinceCall_ > 3.f) return make(CallKind::Alarm);
    }
    // Calm calls: only while the photographer is within range, the first one soon after coming into it.
    const bool inside = distance < profile_.range;
    if (inside && !inRange_) timer_ = rng_.range(.6f, 3.2f);
    inRange_ = inside;
    if (!inside || mood != 0) return none;
    timer_ -= dt;
    if (timer_ > 0.f) return none;
    timer_ = rng_.range(profile_.minGap, profile_.maxGap);
    return audible ? make(CallKind::Call) : none;
}

int selectClip(const std::vector<ClipInfo>& clips, const std::string& species, CallKind kind, float pick, int avoid) {
    std::vector<int> match, any;
    for (size_t i = 0; i < clips.size(); i++) {
        if (clips[i].species != species) continue;
        any.push_back(int(i));
        if (clips[i].kind == kind) match.push_back(int(i));
    }
    std::vector<int>& pool = match.empty() ? any : match;
    if (pool.empty()) return -1;
    if (pool.size() > 1) pool.erase(std::remove(pool.begin(), pool.end(), avoid), pool.end());
    return pool[std::min(size_t(std::clamp(pick, 0.f, .9999f) * float(pool.size())), pool.size() - 1)];
}

}  // namespace wl::audio
