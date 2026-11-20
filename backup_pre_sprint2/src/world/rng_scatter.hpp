// Deterministic random numbers and jittered-grid placement (reproducible from a seed).
#pragma once
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace wl {

struct Pcg32 {
    uint64_t state, inc;
    explicit Pcg32(uint64_t seed = 42, uint64_t seq = 54) : state(0), inc((seq << 1u) | 1u) { next(); state += seed; next(); }
    uint32_t next() {
        uint64_t old = state;
        state = old * 6364136223846793005ULL + inc;
        uint32_t xs = uint32_t(((old >> 18u) ^ old) >> 27u), rot = uint32_t(old >> 59u);
        return (xs >> rot) | (xs << ((32 - rot) & 31));
    }
    float uniform() { return float(next() >> 8) * (1.f / 16777216.f); }
    float range(float a, float b) { return a + (b - a) * uniform(); }
    int irange(int a, int b) { return a + int(next() % uint32_t(b - a + 1)); }
};

struct ScatterPoint {
    glm::vec2 pos;
    float scale;
    float yaw;
    int variant;
};

// Walks a jittered grid; `accept` returns a keep probability from 0 to 1 for a location.
std::vector<ScatterPoint> scatterJittered(glm::vec2 lo, glm::vec2 hi, float cellSize, uint64_t seed, int variants, float scaleMin, float scaleMax,
                                          const std::function<float(glm::vec2)>& accept);

}  // namespace wl
