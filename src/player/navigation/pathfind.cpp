#include "player/navigation/pathfind.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>

namespace wl::world {

float pathLength(const std::vector<glm::vec2>& path) {
    float l = 0.f;
    for (size_t i = 1; i < path.size(); i++) l += glm::distance(path[i - 1], path[i]);
    return l;
}

std::vector<glm::vec2> findPath(glm::vec2 from, glm::vec2 to, glm::vec2 bmin, glm::vec2 bmax, float cell, const std::function<bool(glm::vec2)>& walkable) {
    const int nx = std::max(1, int(std::ceil((bmax.x - bmin.x) / cell))), nz = std::max(1, int(std::ceil((bmax.y - bmin.y) / cell)));
    auto centre = [&](int x, int z) { return glm::vec2(bmin.x + (float(x) + .5f) * cell, bmin.y + (float(z) + .5f) * cell); };
    auto cellOf = [&](glm::vec2 p, int& x, int& z) {
        x = std::clamp(int(std::floor((p.x - bmin.x) / cell)), 0, nx - 1);
        z = std::clamp(int(std::floor((p.y - bmin.y) / cell)), 0, nz - 1);
    };
    std::vector<int8_t> known(size_t(nx) * nz, -1);   // -1 not asked yet, 0 blocked, 1 walkable
    auto ok = [&](int x, int z) {
        if (x < 0 || z < 0 || x >= nx || z >= nz) return false;
        int8_t& k = known[size_t(z) * nx + x];
        if (k < 0) k = walkable(centre(x, z)) ? 1 : 0;
        return k == 1;
    };
    auto snap = [&](glm::vec2 p, int& x, int& z) {
        cellOf(p, x, z);
        if (ok(x, z)) return true;
        for (int r = 1; r <= 6; r++)
            for (int dz = -r; dz <= r; dz++)
                for (int dx = -r; dx <= r; dx++)
                    if (std::max(std::abs(dx), std::abs(dz)) == r && ok(x + dx, z + dz)) { x += dx; z += dz; return true; }
        return false;
    };
    int sx, sz, gx, gz;
    if (!snap(from, sx, sz) || !snap(to, gx, gz)) return {};

    struct Node { float f; int idx; };
    struct Cmp { bool operator()(const Node& a, const Node& b) const { return a.f > b.f || (a.f == b.f && a.idx > b.idx); } };   // idx breaks ties: deterministic
    std::vector<float> g(size_t(nx) * nz, 1e30f);
    std::vector<int> parent(size_t(nx) * nz, -1);
    std::priority_queue<Node, std::vector<Node>, Cmp> open;
    auto h = [&](int x, int z) {
        float dx = std::abs(float(x - gx)), dz = std::abs(float(z - gz));
        return (std::max(dx, dz) + .41421356f * std::min(dx, dz)) * cell;   // octile distance
    };
    int start = sz * nx + sx, goal = gz * nx + gx;
    g[size_t(start)] = 0.f;
    open.push({h(sx, sz), start});
    static const int dxs[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dzs[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty()) {
        Node n = open.top();
        open.pop();
        if (n.idx == goal) break;
        int x = n.idx % nx, z = n.idx / nx;
        float gn = g[size_t(n.idx)];
        if (n.f > gn + h(x, z) + 1e-3f) continue;   // stale entry
        for (int k = 0; k < 8; k++) {
            int ax = x + dxs[k], az = z + dzs[k];
            if (!ok(ax, az)) continue;
            bool diag = k >= 4;
            if (diag && (!ok(x + dxs[k], z) || !ok(x, z + dzs[k]))) continue;   // no cutting corners
            float ng = gn + (diag ? 1.41421356f : 1.f) * cell;
            int ai = az * nx + ax;
            if (ng < g[size_t(ai)]) { g[size_t(ai)] = ng; parent[size_t(ai)] = n.idx; open.push({ng + h(ax, az), ai}); }
        }
    }
    if (parent[size_t(goal)] < 0 && goal != start) return {};
    std::vector<glm::vec2> raw;
    for (int i = goal; i >= 0; i = parent[size_t(i)]) { raw.push_back(centre(i % nx, i / nx)); if (i == start) break; }
    std::reverse(raw.begin(), raw.end());
    raw.front() = from;
    raw.back() = to;
    // String-pull: keep a point only if the straight segment from the last kept point to the next one is not walkable.
    // The test visits every grid cell the segment touches (Amanatides-Woo traversal), so no blocked cell can be clipped.
    auto clear = [&](glm::vec2 a, glm::vec2 b) {
        const float ax = (a.x - bmin.x) / cell, az = (a.y - bmin.y) / cell, bx = (b.x - bmin.x) / cell, bz = (b.y - bmin.y) / cell;
        int x = int(std::floor(ax)), z = int(std::floor(az));
        const int ex = int(std::floor(bx)), ez = int(std::floor(bz));
        const float dx = bx - ax, dz = bz - az, inf = 1e30f;
        const int sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
        float tx = dx != 0.f ? ((dx > 0 ? float(x + 1) - ax : ax - float(x)) / std::abs(dx)) : inf;
        float tz = dz != 0.f ? ((dz > 0 ? float(z + 1) - az : az - float(z)) / std::abs(dz)) : inf;
        const float dtx = dx != 0.f ? 1.f / std::abs(dx) : inf, dtz = dz != 0.f ? 1.f / std::abs(dz) : inf;
        for (int guard = 0; guard < nx + nz + 8; guard++) {
            if (!ok(x, z)) return false;
            if (x == ex && z == ez) return true;
            if (tx < tz) { x += sx; tx += dtx; } else { z += sz; tz += dtz; }
        }
        return false;
    };
    std::vector<glm::vec2> out{raw.front()};
    size_t last = 0;
    for (size_t i = 2; i < raw.size(); i++)
        if (!clear(raw[last], raw[i])) { out.push_back(raw[i - 1]); last = i - 1; }
    out.push_back(raw.back());
    return out;
}

}  // namespace wl::world
