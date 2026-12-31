#include "engine/rng_scatter.hpp"

#include <cmath>

namespace wl {

std::vector<ScatterPoint> scatterJittered(glm::vec2 lo, glm::vec2 hi, float cell, uint64_t seed, int variants, float sMin, float sMax,
                                          const std::function<float(glm::vec2)>& accept) {
    std::vector<ScatterPoint> out;
    Pcg32 rng(seed);
    int nx = int((hi.x - lo.x) / cell), nz = int((hi.y - lo.y) / cell);
    for (int z = 0; z < nz; z++)
        for (int x = 0; x < nx; x++) {
            glm::vec2 p = lo + (glm::vec2(x, z) + glm::vec2(rng.uniform(), rng.uniform())) * cell;
            float keep = accept(p);
            float roll = rng.uniform();
            ScatterPoint s;
            s.pos = p;
            // Draw all per-cell randoms unconditionally so accept() changes do not shift later cells.
            s.scale = rng.range(sMin, sMax);
            s.yaw = rng.range(0.f, 6.2831853f);
            s.variant = variants > 1 ? rng.irange(0, variants - 1) : 0;
            if (roll < keep) out.push_back(s);
        }
    return out;
}

}  // namespace wl
