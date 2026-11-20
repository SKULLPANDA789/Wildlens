// Safari wildlife (elephant, lion, plains zebra): original models authored in code. Included by cook_main.cpp.
//
// No downloaded mesh, texture or animation is used. Each animal is described as a skeleton plus a set of rounded primitives
// (round cones and ellipsoids) attached to its joints. The cooker:
//   1. polygonises the smooth union of the primitives (naive surface nets on a regular grid, vertices projected onto the surface),
//   2. simplifies that surface into three levels of detail (meshoptimizer),
//   3. skins every vertex to the joints of the primitives nearest to it,
//   4. unwraps each level by body part and facing direction into one atlas, and bakes colour, a detail normal map and an
//      occlusion / roughness map by evaluating procedural 3D patterns (stripes, mane, skin wrinkles) at every texel,
//   5. generates the animation clips (idle, walk, trot, run, eat) with two-bone leg IK so that planted feet do not slide.
// Everything is deterministic: the same source gives the same files.
//
// Conventions as in the other animal assets: metres, Y up, the animal faces +Z, +X is its left side, hooves stand on y = 0.
// Joint names follow the existing rigs (Hips, Spine, Chest, Neck, Head, UpperArm/Forearm/Paw, Thigh/Shin/Foot, Tail, Ear) so the
// runtime finds the head, the neck and the feet the same way.
namespace safari {

constexpr float kPi = 3.14159265358979f;

// ------------------------------------------------------------------------------------ noise ---
static inline float hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / float(0xFFFFFF);
}
static float vnoise(vec3 p) {   // value noise, 0..1
    vec3 f = glm::floor(p), t = p - f;
    t = t * t * (3.f - 2.f * t);
    int x = int(f.x), y = int(f.y), z = int(f.z);
    auto L = [](float a, float b, float k) { return a + (b - a) * k; };
    float c00 = L(hash3(x, y, z), hash3(x + 1, y, z), t.x), c10 = L(hash3(x, y + 1, z), hash3(x + 1, y + 1, z), t.x);
    float c01 = L(hash3(x, y, z + 1), hash3(x + 1, y, z + 1), t.x), c11 = L(hash3(x, y + 1, z + 1), hash3(x + 1, y + 1, z + 1), t.x);
    return L(L(c00, c10, t.y), L(c01, c11, t.y), t.z);
}
static float fbm(vec3 p, int oct) {
    float a = .5f, s = 0.f, n = 0.f;
    for (int i = 0; i < oct; i++) { s += a * vnoise(p); n += a; p = p * 2.03f + vec3(17.1f, 3.7f, 9.2f); a *= .5f; }
    return s / n;
}
static float ridged(vec3 p, int oct) {   // creases: 1 on a ridge line, falling away from it
    float a = .5f, s = 0.f, n = 0.f;
    for (int i = 0; i < oct; i++) { float v = 1.f - std::abs(2.f * vnoise(p) - 1.f); s += a * v * v; n += a; p = p * 2.11f + vec3(5.3f, 11.9f, 2.4f); a *= .5f; }
    return s / n;
}
static inline float sstep(float a, float b, float x) { float t = glm::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }

// --------------------------------------------------------------------------------- the model ---
enum Tag { T_BODY, T_HEAD, T_MUZZLE, T_EYE, T_EAR, T_MANE, T_LEG, T_HOOF, T_TAIL, T_TUFT, T_TUSK, T_TRUNK, T_COUNT };

struct Bone { std::string name; int parent; vec3 pos; };

struct Prim {
    bool ellipsoid = false;
    vec3 a{0}, b{0};          // round cone end points (ellipsoid: a = centre)
    float ra = .1f, rb = .1f; // radii at a and b
    vec3 rad{1};              // ellipsoid radii
    float squashX = 1.f;      // round cone: lateral squash (necks and crests are deeper than they are wide)
    int joint = 0;            // skinning joint
    int part = 0;             // atlas part (charts never mix parts)
    int tag = T_BODY;         // colour region
    float k = .05f;           // smooth-union radius
    float rough = 0.f;        // surface noise amplitude (mane)
    vec3 stripeDir{0, 0, 1};  // zebra: stripes run across this direction...
    float stripeFreq = 0.f;   // ...at this many per metre (0 = this primitive does not vote)
    float stripeOff = 0.f;    // phase offset, set by chainStripes so the pattern is continuous where primitives join
    vec3 bc{0}; float br = 0; // bounding sphere
};

struct Leg { int upper, lower, foot; float bend; vec3 rest; };   // bend +1: the middle joint folds forward, -1: backward

struct Animal {
    std::string name;
    std::vector<Bone> bones;
    std::vector<Prim> prims;
    std::vector<Leg> legs;      // order: front left, front right, hind left, hind right
    float cell = .015f;         // polygonisation cell
    float skinSigma = .04f;     // skin-weight falloff
    int texSize = 2048;       // colour atlas; the normal and occlusion maps are stored at half this size
    int lodTris[3] = {52000, 7000, 2200};
    uint32_t matFlags = 0;
    int bone(const char* n) const { for (size_t i = 0; i < bones.size(); i++) if (bones[i].name == n) return int(i); std::cerr << "safari: no bone " << n << "\n"; std::exit(3); }
    // Surface colour (sRGB 0..1), roughness and a bump height field (metres) at a point of the bind-pose surface.
    std::function<void(const Animal&, vec3 p, vec3 n, const float* tagW, float stripe, vec3& rgb, float& rough)> shade;
    std::function<float(const Animal&, vec3 p, const float* tagW)> bump;
};

static float primDist(const Prim& P, vec3 p) {
    float d;
    if (P.ellipsoid) {
        vec3 q = p - P.a;
        float k0 = glm::length(q / P.rad), k1 = glm::length(q / (P.rad * P.rad));
        d = k1 > 1e-9f ? k0 * (k0 - 1.f) / k1 : -std::min({P.rad.x, P.rad.y, P.rad.z});
    } else {
        vec3 c = (P.a + P.b) * .5f, q = p;
        q.x = c.x + (p.x - c.x) / P.squashX;
        vec3 ba = P.b - P.a, pa = q - P.a;
        float l2 = glm::dot(ba, ba);
        if (l2 < 1e-10f) d = glm::length(pa) - P.ra;
        else {
            float rr = P.ra - P.rb, a2 = l2 - rr * rr, il2 = 1.f / l2;
            float y = glm::dot(pa, ba), z = y - l2;
            vec3 xv = pa * l2 - ba * y;
            float x2 = glm::dot(xv, xv), y2 = y * y * l2, z2 = z * z * l2;
            float kk = (rr > 0 ? 1.f : rr < 0 ? -1.f : 0.f) * rr * rr * x2;
            if ((z > 0 ? 1.f : -1.f) * a2 * z2 > kk) d = std::sqrt(x2 + z2) * il2 - P.rb;
            else if ((y > 0 ? 1.f : -1.f) * a2 * y2 < kk) d = std::sqrt(x2 + y2) * il2 - P.ra;
            else d = (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - P.ra;
        }
        d *= std::min(P.squashX, 1.f);
    }
    if (P.rough > 0.f) d -= P.rough * (fbm(vec3(std::abs(p.x), p.y, p.z) * 9.f, 3) - .35f);
    return d;
}
static inline float smin(float a, float b, float k) {
    float h = std::max(k - std::abs(a - b), 0.f) / k;
    return std::min(a, b) - h * h * k * .25f;
}
static void finishPrims(Animal& A) {
    for (auto& P : A.prims) {
        if (P.ellipsoid) { P.bc = P.a; P.br = std::max({P.rad.x, P.rad.y, P.rad.z}); }
        else { P.bc = (P.a + P.b) * .5f; P.br = glm::length(P.b - P.a) * .5f + std::max(P.ra, P.rb) * std::max(1.f, P.squashX); }
        P.br += P.k + P.rough + .002f;
    }
}
// Stripes are counted along each primitive's own direction. Left alone, two neighbouring primitives would disagree about the
// count where they meet and the blend between them would squeeze dozens of stripes into a few centimetres. So each primitive,
// in the order it was added, starts its count from whatever the primitives before it say at the point where it is attached.
static void chainStripes(Animal& A, float sigma) {
    finishPrims(A);
    for (size_t i = 0; i < A.prims.size(); i++) {
        Prim& P = A.prims[i];
        if (P.stripeFreq <= 0.f) continue;
        const vec3 anchor = P.a;
        float sum = 0.f, sw = 0.f;
        for (size_t k = 0; k < i; k++) {
            const Prim& Q = A.prims[k];
            if (Q.stripeFreq <= 0.f) continue;
            float w = std::exp(-std::max(primDist(Q, anchor), 0.f) / sigma);
            sum += w * (glm::dot(anchor, Q.stripeDir) * Q.stripeFreq + Q.stripeOff);
            sw += w;
        }
        P.stripeOff = (sw > 1e-4f ? sum / sw : 0.f) - glm::dot(anchor, P.stripeDir) * P.stripeFreq;
    }
}
// The whole animal: smooth union of the primitives, cut flat at the ground.
static float sdf(const Animal& A, vec3 p) {
    float d = 1e3f;
    for (auto& P : A.prims) {
        vec3 q = p - P.bc;
        float reach = P.br + .02f;
        if (glm::dot(q, q) > reach * reach) continue;
        d = d > 100.f ? primDist(P, p) : smin(d, primDist(P, p), P.k);
    }
    return std::max(d, -p.y);
}
static vec3 gradient(const Animal& A, vec3 p, float e) {
    vec3 g(sdf(A, p + vec3(e, 0, 0)) - sdf(A, p - vec3(e, 0, 0)), sdf(A, p + vec3(0, e, 0)) - sdf(A, p - vec3(0, e, 0)), sdf(A, p + vec3(0, 0, e)) - sdf(A, p - vec3(0, 0, e)));
    float l = glm::length(g);
    return l > 1e-9f ? g / l : vec3(0, 1, 0);
}

// What the surface is made of at p: soft weights per colour tag, the atlas part and the skin joints.
struct Sample { float tagW[T_COUNT]; int part; float stripe; };
static Sample sampleAt(const Animal& A, vec3 p, float sigma) {
    Sample s{};
    float best = 1e9f, wsum = 0.f, sw = 0.f;
    s.part = 0;
    s.stripe = 0.f;
    for (auto& P : A.prims) {
        vec3 q = p - P.bc;
        float reach = P.br + sigma * 6.f;
        if (glm::dot(q, q) > reach * reach) continue;
        float d = primDist(P, p);
        if (d < best) { best = d; s.part = P.part; }
        float w = std::exp(-std::max(d, 0.f) / sigma);
        s.tagW[P.tag] += w;
        wsum += w;
        if (P.stripeFreq > 0.f) { s.stripe += w * (glm::dot(p, P.stripeDir) * P.stripeFreq + P.stripeOff); sw += w; }
    }
    if (wsum > 0.f) for (float& t : s.tagW) t /= wsum;
    if (sw > 0.f) s.stripe /= sw;
    return s;
}
static void skinWeights(const Animal& A, vec3 p, uint8_t j[4], uint8_t w[4]) {
    std::vector<float> acc(A.bones.size(), 0.f);
    float best = 1e9f;
    int bestJoint = 0;
    for (auto& P : A.prims) {
        vec3 q = p - P.bc;
        float reach = P.br + A.skinSigma * 5.f;
        if (glm::dot(q, q) > reach * reach) continue;
        float d = primDist(P, p);
        if (d < best) { best = d; bestJoint = P.joint; }
        acc[size_t(P.joint)] += std::exp(-std::max(d, 0.f) / A.skinSigma);
    }
    std::vector<std::pair<float, int>> s;
    for (size_t i = 0; i < acc.size(); i++) if (acc[i] > 0.f) s.push_back({acc[i], int(i)});
    std::sort(s.begin(), s.end(), [](auto& x, auto& y) { return x.first != y.first ? x.first > y.first : x.second < y.second; });
    if (s.empty()) s.push_back({1.f, bestJoint});
    int n = std::min<int>(4, int(s.size()));
    float tot = 0.f;
    for (int i = 0; i < n; i++) tot += s[size_t(i)].first;
    int used = 0;
    for (int i = 0; i < 4; i++) {
        if (i < n) {
            int v = i + 1 == n ? 255 - used : int(s[size_t(i)].first / tot * 255.f);
            v = std::clamp(v, 0, 255 - used);
            j[i] = uint8_t(s[size_t(i)].second); w[i] = uint8_t(v); used += v;
        } else { j[i] = 0; w[i] = 0; }
    }
    if (w[0] == 0) { j[0] = uint8_t(s[0].second); w[0] = 255; }
}

// ------------------------------------------------------------------------------ surface nets ---
struct Mesh { std::vector<vec3> pos; std::vector<uint32_t> idx; };

static Mesh polygonise(const Animal& A) {
    vec3 lo(1e9f), hi(-1e9f);
    for (auto& P : A.prims) { lo = glm::min(lo, P.bc - vec3(P.br)); hi = glm::max(hi, P.bc + vec3(P.br)); }
    lo -= vec3(A.cell * 2.f); hi += vec3(A.cell * 2.f);
    lo.y = -A.cell * 2.5f;
    const float h = A.cell;
    const int nx = int(std::ceil((hi.x - lo.x) / h)) + 1, ny = int(std::ceil((hi.y - lo.y) / h)) + 1, nz = int(std::ceil((hi.z - lo.z) / h)) + 1;
    auto at = [&](int i, int j, int k) { return size_t(i) + size_t(nx) * (size_t(j) + size_t(ny) * size_t(k)); };
    std::vector<float> v(size_t(nx) * ny * nz);
    parallelFor(nz, [&](int k) {
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) v[at(i, j, k)] = sdf(A, lo + vec3(float(i), float(j), float(k)) * h);
    });
    std::vector<int32_t> cellVert(v.size(), -1);
    Mesh m;
    static const int corner[8][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}};
    static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int k = 0; k + 1 < nz; k++)
        for (int j = 0; j + 1 < ny; j++)
            for (int i = 0; i + 1 < nx; i++) {
                float c[8];
                int neg = 0;
                for (int q = 0; q < 8; q++) { c[q] = v[at(i + corner[q][0], j + corner[q][1], k + corner[q][2])]; neg += c[q] < 0.f; }
                if (neg == 0 || neg == 8) continue;
                vec3 sum(0);
                int n = 0;
                for (auto& e : edges) {
                    float a = c[e[0]], b = c[e[1]];
                    if ((a < 0.f) == (b < 0.f)) continue;
                    float t = a / (a - b);
                    vec3 pa(float(corner[e[0]][0]), float(corner[e[0]][1]), float(corner[e[0]][2])), pb(float(corner[e[1]][0]), float(corner[e[1]][1]), float(corner[e[1]][2]));
                    sum += pa + (pb - pa) * t;
                    n++;
                }
                cellVert[at(i, j, k)] = int32_t(m.pos.size());
                m.pos.push_back(lo + (vec3(float(i), float(j), float(k)) + sum / float(n)) * h);
            }
    auto quad = [&](int32_t a, int32_t b, int32_t c, int32_t d, bool flip) {
        if (a < 0 || b < 0 || c < 0 || d < 0) return;
        if (flip) std::swap(b, d);
        // Split along the shorter diagonal.
        if (glm::distance(m.pos[size_t(a)], m.pos[size_t(c)]) <= glm::distance(m.pos[size_t(b)], m.pos[size_t(d)])) {
            for (int32_t x : {a, b, c, a, c, d}) m.idx.push_back(uint32_t(x));
        } else {
            for (int32_t x : {a, b, d, b, c, d}) m.idx.push_back(uint32_t(x));
        }
    };
    for (int k = 1; k + 1 < nz; k++)
        for (int j = 1; j + 1 < ny; j++)
            for (int i = 1; i + 1 < nx; i++) {
                bool s0 = v[at(i, j, k)] < 0.f;
                if (s0 != (v[at(i + 1, j, k)] < 0.f)) quad(cellVert[at(i, j - 1, k - 1)], cellVert[at(i, j, k - 1)], cellVert[at(i, j, k)], cellVert[at(i, j - 1, k)], !s0);
                if (s0 != (v[at(i, j + 1, k)] < 0.f)) quad(cellVert[at(i - 1, j, k - 1)], cellVert[at(i - 1, j, k)], cellVert[at(i, j, k)], cellVert[at(i, j, k - 1)], !s0);
                if (s0 != (v[at(i, j, k + 1)] < 0.f)) quad(cellVert[at(i - 1, j - 1, k)], cellVert[at(i, j - 1, k)], cellVert[at(i, j, k)], cellVert[at(i - 1, j, k)], !s0);
            }
    // Pull the vertices onto the surface (the cell average sits a little inside sharp curves).
    parallelFor(int(m.pos.size()), [&](int i) {
        vec3 p = m.pos[size_t(i)];
        for (int it = 0; it < 3; it++) {
            float d = sdf(A, p);
            if (std::abs(d) < h * .01f) break;
            p -= gradient(A, p, h * .4f) * glm::clamp(d, -h, h) * .9f;
        }
        p.y = std::max(p.y, 0.f);
        m.pos[size_t(i)] = p;
    });
    // Make every triangle face outwards (the winding rule above depends on the edge direction; this settles it for certain).
    int flipped = 0;
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        vec3 a = m.pos[m.idx[t]], b = m.pos[m.idx[t + 1]], c = m.pos[m.idx[t + 2]];
        vec3 fn = glm::cross(b - a, c - a);
        if (glm::dot(fn, gradient(A, (a + b + c) / 3.f, h * .5f)) < 0.f) { std::swap(m.idx[t + 1], m.idx[t + 2]); flipped++; }
    }
    // Drop degenerate triangles.
    std::vector<uint32_t> keep;
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        uint32_t a = m.idx[t], b = m.idx[t + 1], c = m.idx[t + 2];
        if (a == b || b == c || a == c) continue;
        if (glm::length(glm::cross(m.pos[b] - m.pos[a], m.pos[c] - m.pos[a])) < 1e-10f) continue;
        keep.insert(keep.end(), {a, b, c});
    }
    m.idx.swap(keep);
    std::cout << "    grid " << nx << "x" << ny << "x" << nz << ", surface " << m.pos.size() << " vertices, " << m.idx.size() / 3 << " triangles (" << flipped << " re-wound)\n";
    return m;
}

static Mesh simplifyTo(const Mesh& src, size_t targetTris) {
    Mesh out;
    std::vector<uint32_t> idx(src.idx.size());
    float err = 0.f;
    size_t n = src.idx.size();
    if (src.idx.size() / 3 > targetTris) n = meshopt_simplify(idx.data(), src.idx.data(), src.idx.size(), &src.pos[0].x, src.pos.size(), sizeof(vec3), targetTris * 3, .02f, 0, &err);
    else idx = src.idx;
    idx.resize(n);
    std::vector<int32_t> remap(src.pos.size(), -1);
    for (uint32_t i : idx) {
        if (remap[i] < 0) { remap[i] = int32_t(out.pos.size()); out.pos.push_back(src.pos[i]); }
        out.idx.push_back(uint32_t(remap[i]));
    }
    return out;
}

// ------------------------------------------------------------------------------------ atlas ---
// A chart is one body part seen from one of the six axis directions. u and v are world metres along the chart's two axes.
struct ChartAxes { vec3 u, v; };
static ChartAxes chartAxes(int axis) {
    switch (axis) {
        case 0: return {vec3(0, 0, 1), vec3(0, 1, 0)};    // +X
        case 1: return {vec3(0, 0, -1), vec3(0, 1, 0)};   // -X
        case 2: return {vec3(1, 0, 0), vec3(0, 0, 1)};    // +Y
        case 3: return {vec3(1, 0, 0), vec3(0, 0, -1)};   // -Y
        case 4: return {vec3(-1, 0, 0), vec3(0, 1, 0)};   // +Z
        default: return {vec3(1, 0, 0), vec3(0, 1, 0)};   // -Z
    }
}
struct Chart { vec2 lo{1e9f}, hi{-1e9f}; vec2 origin{0}; bool used = false; };
struct LodMesh {
    Mesh m;
    std::vector<vec3> nor;
    std::vector<int> triChart;      // chart key per triangle
    std::vector<RawVertex> verts;   // after the chart split
    std::vector<uint32_t> idx;
};

static void buildAnimal(Animal& A, fmt::Model& model) {
    finishPrims(A);
    std::cout << "  " << A.name << ": " << A.prims.size() << " primitives, " << A.bones.size() << " joints\n";
    Mesh dense = polygonise(A);
    LodMesh lod[3];
    lod[0].m = simplifyTo(dense, size_t(A.lodTris[0]));
    lod[1].m = simplifyTo(lod[0].m, size_t(A.lodTris[1]));
    lod[2].m = simplifyTo(lod[1].m, size_t(A.lodTris[2]));
    const float sig = A.skinSigma * .6f;
    constexpr int kParts = 16;
    std::vector<Chart> charts(kParts * 6);
    for (auto& L : lod) {
        L.nor.resize(L.m.pos.size());
        parallelFor(int(L.m.pos.size()), [&](int i) { L.nor[size_t(i)] = gradient(A, L.m.pos[size_t(i)], A.cell * .6f); });
        L.triChart.resize(L.m.idx.size() / 3);
        parallelFor(int(L.triChart.size()), [&](int t) {
            vec3 a = L.m.pos[L.m.idx[size_t(t) * 3]], b = L.m.pos[L.m.idx[size_t(t) * 3 + 1]], c = L.m.pos[L.m.idx[size_t(t) * 3 + 2]];
            vec3 fn = glm::cross(b - a, c - a), an = glm::abs(fn);
            int axis = an.x >= an.y && an.x >= an.z ? (fn.x >= 0 ? 0 : 1) : an.y >= an.z ? (fn.y >= 0 ? 2 : 3) : (fn.z >= 0 ? 4 : 5);
            int part = std::clamp(sampleAt(A, (a + b + c) / 3.f, sig).part, 0, kParts - 1);
            L.triChart[size_t(t)] = part * 6 + axis;
        });
        for (size_t t = 0; t < L.triChart.size(); t++) {
            Chart& C = charts[size_t(L.triChart[t])];
            ChartAxes ax = chartAxes(L.triChart[t] % 6);
            C.used = true;
            for (int q = 0; q < 3; q++) {
                vec3 p = L.m.pos[L.m.idx[t * 3 + size_t(q)]];
                vec2 uv(glm::dot(p, ax.u), glm::dot(p, ax.v));
                C.lo = glm::min(C.lo, uv); C.hi = glm::max(C.hi, uv);
            }
        }
    }
    // Shelf-pack the chart rectangles into a square atlas at one texel density.
    const int S = A.texSize;
    const float padPx = 10.f;
    std::vector<int> order;
    float area = 0.f;
    for (size_t i = 0; i < charts.size(); i++) if (charts[i].used) { order.push_back(int(i)); vec2 d = charts[i].hi - charts[i].lo; area += d.x * d.y; }
    std::sort(order.begin(), order.end(), [&](int x, int y) { float hx = charts[size_t(x)].hi.y - charts[size_t(x)].lo.y, hy = charts[size_t(y)].hi.y - charts[size_t(y)].lo.y; return hx != hy ? hx > hy : x < y; });
    float side = std::sqrt(area) * 1.02f;
    for (int attempt = 0; attempt < 400; attempt++, side *= 1.02f) {
        const float pad = padPx * side / float(S);
        float x = pad, y = pad, rowH = 0.f;
        bool ok = true;
        for (int ci : order) {
            Chart& C = charts[size_t(ci)];
            vec2 d = C.hi - C.lo;
            if (d.x + 2.f * pad > side) { ok = false; break; }
            if (x + d.x + pad > side) { x = pad; y += rowH + pad; rowH = 0.f; }
            C.origin = vec2(x, y);
            x += d.x + pad;
            rowH = std::max(rowH, d.y);
        }
        if (ok && y + rowH + pad <= side) break;
    }
    std::cout << "    atlas " << order.size() << " charts, " << S << " px for " << side << " m (" << float(S) / side << " texels per metre)\n";

    // Split every level's vertices by chart and give them UVs, tangents and skin weights.
    for (auto& L : lod) {
        std::map<std::pair<uint32_t, int>, uint32_t> made;
        for (size_t t = 0; t < L.triChart.size(); t++) {
            const int key = L.triChart[t];
            const Chart& C = charts[size_t(key)];
            const ChartAxes ax = chartAxes(key % 6);
            for (int q = 0; q < 3; q++) {
                uint32_t vi = L.m.idx[t * 3 + size_t(q)];
                auto it = made.find({vi, key});
                if (it == made.end()) {
                    RawVertex r;
                    r.pos = L.m.pos[vi];
                    r.nor = L.nor[vi];
                    vec2 uv = (C.origin + vec2(glm::dot(r.pos, ax.u), glm::dot(r.pos, ax.v)) - C.lo) / side;
                    r.uv = uv;
                    vec3 tg = ax.u - r.nor * glm::dot(r.nor, ax.u);
                    if (glm::length(tg) < 1e-4f) tg = ax.v - r.nor * glm::dot(r.nor, ax.v);
                    tg = glm::normalize(tg);
                    r.tan = vec4(tg, glm::dot(glm::cross(r.nor, tg), ax.v) < 0.f ? -1.f : 1.f);
                    it = made.emplace(std::make_pair(vi, key), uint32_t(L.verts.size())).first;
                    L.verts.push_back(r);
                }
                L.idx.push_back(it->second);
            }
        }
        parallelFor(int(L.verts.size()), [&](int i) { skinWeights(A, L.verts[size_t(i)].pos, L.verts[size_t(i)].j, L.verts[size_t(i)].w); });
    }

    // Bake: find, for every texel, the triangle that covers it (level 0 first, so the coarser levels only fill what it left).
    struct Texel { int lod = -1; uint32_t tri = 0; float w0 = 0, w1 = 0; };
    std::vector<Texel> tex(size_t(S) * S);
    for (int li = 0; li < 3; li++) {
        auto& L = lod[li];
        for (size_t t = 0; t + 2 < L.idx.size(); t += 3) {
            vec2 a = L.verts[L.idx[t]].uv * float(S), b = L.verts[L.idx[t + 1]].uv * float(S), c = L.verts[L.idx[t + 2]].uv * float(S);
            float ar = edge(a, b, c);
            if (std::abs(ar) < 1e-7f) continue;
            int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))) - 1), x1 = std::min(S - 1, int(std::ceil(std::max({a.x, b.x, c.x}))) + 1);
            int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))) - 1), y1 = std::min(S - 1, int(std::ceil(std::max({a.y, b.y, c.y}))) + 1);
            const float slack = .75f / std::max(1.f, std::sqrt(std::abs(ar)));
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    vec2 p(float(x) + .5f, float(y) + .5f);
                    float w0 = edge(b, c, p) / ar, w1 = edge(c, a, p) / ar, w2 = 1.f - w0 - w1;
                    if (w0 < -slack || w1 < -slack || w2 < -slack) continue;
                    Texel& T = tex[size_t(y) * S + size_t(x)];
                    bool inside = w0 >= 0.f && w1 >= 0.f && w2 >= 0.f;
                    if (T.lod >= 0 && (T.lod < li || !inside)) continue;
                    T.lod = li; T.tri = uint32_t(t); T.w0 = w0; T.w1 = w1;
                }
        }
    }
    std::vector<uint8_t> col(size_t(S) * S * 4, 0), nrm(size_t(S) * S * 4, 0), orm(size_t(S) * S * 4, 0);
    std::vector<uint8_t> covered(size_t(S) * S, 0);
    parallelFor(S, [&](int y) {
        for (int x = 0; x < S; x++) {
            const size_t ti = size_t(y) * S + size_t(x);
            const Texel& T = tex[ti];
            if (T.lod < 0) continue;
            auto& L = lod[T.lod];
            const RawVertex& va = L.verts[L.idx[T.tri]], &vb = L.verts[L.idx[T.tri + 1]], &vc = L.verts[L.idx[T.tri + 2]];
            const float w2 = 1.f - T.w0 - T.w1;
            vec3 p = va.pos * T.w0 + vb.pos * T.w1 + vc.pos * w2;
            vec3 n = glm::normalize(va.nor * T.w0 + vb.nor * T.w1 + vc.nor * w2);
            Sample s = sampleAt(A, p, sig);
            vec3 rgb(.5f);
            float rough = .85f;
            A.shade(A, p, n, s.tagW, s.stripe, rgb, rough);
            // Occlusion from the shape itself: how much room there is above the surface at three ranges.
            float ao = 0.f;
            const float reach[3] = {A.cell * 3.f, A.cell * 8.f, A.cell * 18.f};
            for (float r : reach) ao += glm::clamp(sdf(A, p + n * r) / r, 0.f, 1.f);
            ao = glm::mix(.42f, 1.f, ao / 3.f);
            // Detail normal from the bump height field, in the same tangent frame the shader rebuilds.
            vec3 tg = glm::normalize(vec3(va.tan) * T.w0 + vec3(vb.tan) * T.w1 + vec3(vc.tan) * w2);
            tg = glm::normalize(tg - n * glm::dot(n, tg));
            vec3 bt = glm::cross(n, tg) * va.tan.w;
            const float e = .003f;
            float h0 = A.bump(A, p, s.tagW), hu = A.bump(A, p + tg * e, s.tagW), hv = A.bump(A, p + bt * e, s.tagW);
            vec3 nt = glm::normalize(vec3(-(hu - h0) / e, -(hv - h0) / e, 1.f));
            uint8_t* c = &col[ti * 4];
            for (int k = 0; k < 3; k++) c[k] = uint8_t(glm::clamp(rgb[k], 0.f, 1.f) * 255.f + .5f);
            c[3] = 255;
            uint8_t* q = &nrm[ti * 4];
            q[0] = uint8_t(glm::clamp(nt.x * .5f + .5f, 0.f, 1.f) * 255.f + .5f); q[1] = uint8_t(glm::clamp(nt.y * .5f + .5f, 0.f, 1.f) * 255.f + .5f); q[2] = 255; q[3] = 255;
            uint8_t* o = &orm[ti * 4];
            o[0] = uint8_t(ao * 255.f + .5f); o[1] = uint8_t(glm::clamp(rough, 0.f, 1.f) * 255.f + .5f); o[2] = 0; o[3] = 255;
            covered[ti] = 1;
        }
    });
    // Spread the covered texels outwards so mip-mapping never pulls in an empty neighbour.
    for (int it = 0; it < 12; it++) {
        std::vector<uint8_t> next = covered;
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++) {
                const size_t i = size_t(y) * S + size_t(x);
                if (covered[i]) continue;
                int sum[3][3] = {}, n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= S || yy >= S) continue;
                        const size_t j = size_t(yy) * S + size_t(xx);
                        if (!covered[j]) continue;
                        for (int k = 0; k < 3; k++) { sum[0][k] += col[j * 4 + size_t(k)]; sum[1][k] += nrm[j * 4 + size_t(k)]; sum[2][k] += orm[j * 4 + size_t(k)]; }
                        n++;
                    }
                if (!n) continue;
                for (int k = 0; k < 3; k++) { col[i * 4 + size_t(k)] = uint8_t(sum[0][k] / n); nrm[i * 4 + size_t(k)] = uint8_t(sum[1][k] / n); orm[i * 4 + size_t(k)] = uint8_t(sum[2][k] / n); }
                col[i * 4 + 3] = nrm[i * 4 + 3] = orm[i * 4 + 3] = 255;
                next[i] = 1;
            }
        covered.swap(next);
    }
    for (size_t i = 0; i < covered.size(); i++)
        if (!covered[i]) { col[i * 4] = col[i * 4 + 1] = col[i * 4 + 2] = 96; col[i * 4 + 3] = 255; nrm[i * 4] = nrm[i * 4 + 1] = 128; nrm[i * 4 + 2] = nrm[i * 4 + 3] = 255; orm[i * 4] = 255; orm[i * 4 + 1] = 216; orm[i * 4 + 2] = 0; orm[i * 4 + 3] = 255; }
    fmt::Material mat;
    mat.name = "skin";
    mat.base = A.name + "_skin_c"; mat.normal = A.name + "_skin_n"; mat.orm = A.name + "_skin_o";
    mat.rough = 1.f; mat.metal = 0.f; mat.flags = A.matFlags;
    writeTexture(gOut / "tex" / (mat.base + ".wlt"), col, S, S, TexKind::ColorSrgb, S);
    writeTexture(gOut / "tex" / (mat.normal + ".wlt"), nrm, S, S, TexKind::Normal, S / 2);
    writeTexture(gOut / "tex" / (mat.orm + ".wlt"), orm, S, S, TexKind::Linear, S / 2);
    if (std::getenv("WL_SAFARI_PREVIEW")) {   // optional PNG copies of the colour atlas, for inspection only
        fs::create_directories(std::getenv("WL_SAFARI_PREVIEW"));
        std::string out = std::string(std::getenv("WL_SAFARI_PREVIEW")) + "/" + A.name + "_skin_c.ppm";
        std::ofstream f(out, std::ios::binary);
        f << "P6\n" << S << " " << S << "\n255\n";
        for (int y = S - 1; y >= 0; y--) for (int x = 0; x < S; x++) f.write(reinterpret_cast<const char*>(&col[(size_t(y) * S + size_t(x)) * 4]), 3);
    }
    model.materials.push_back(mat);

    // Vertex and index buffers: the three levels one after another, each with its own vertices.
    for (auto& L : lod) {
        const uint32_t base = uint32_t(model.vertices.size());
        for (auto& v : L.verts) model.vertices.push_back(toFinal(v));
        std::vector<uint32_t> idx = L.idx;
        meshopt_optimizeVertexCache(idx.data(), idx.data(), idx.size(), L.verts.size());
        fmt::Submesh sm;
        sm.firstIndex = uint32_t(model.indices.size());
        sm.indexCount = uint32_t(idx.size());
        sm.material = 0;
        for (uint32_t i : idx) model.indices.push_back(base + i);
        fmt::Lod l;
        l.subs.push_back(sm);
        model.lods.push_back(l);
        std::cout << "    lod: " << idx.size() / 3 << " triangles, " << L.verts.size() << " vertices\n";
    }
    // Skeleton: joints carry no bind rotation, so a joint's local translation is its offset from its parent.
    model.joints.resize(A.bones.size());
    model.bindPose.resize(A.bones.size());
    for (size_t i = 0; i < A.bones.size(); i++) {
        model.joints[i].name = A.bones[i].name;
        model.joints[i].parent = A.bones[i].parent;
        model.joints[i].inverseBind = glm::translate(mat4(1.f), -A.bones[i].pos);
        model.bindPose[i].t = A.bones[i].pos - (A.bones[i].parent >= 0 ? A.bones[size_t(A.bones[i].parent)].pos : vec3(0));
    }
    model.skeletonRoot = mat4(1.f);
}

// -------------------------------------------------------------------------------- animation ---
struct Pose {
    std::vector<quat> r;   // local rotation
    std::vector<vec3> t;   // local translation offset from the bind pose
    explicit Pose(size_t n) : r(n, quat(1, 0, 0, 0)), t(n, vec3(0)) {}
};
static inline quat rx(float a) { return glm::angleAxis(a, vec3(1, 0, 0)); }   // + lowers a forward-pointing bone / swings a hanging bone backwards
static inline quat ry(float a) { return glm::angleAxis(a, vec3(0, 1, 0)); }
static inline quat rz(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
static vec3 localOf(const Animal& A, int j) { return A.bones[size_t(j)].pos - (A.bones[size_t(j)].parent >= 0 ? A.bones[size_t(A.bones[size_t(j)].parent)].pos : vec3(0)); }
static void worldOf(const Animal& A, const Pose& P, int j, vec3& pos, quat& rot) {
    std::vector<int> chain;
    for (int k = j; k >= 0; k = A.bones[size_t(k)].parent) chain.push_back(k);
    pos = vec3(0); rot = quat(1, 0, 0, 0);
    for (size_t i = chain.size(); i-- > 0;) {
        int k = chain[i];
        pos += rot * (localOf(A, k) + P.t[size_t(k)]);
        rot = rot * P.r[size_t(k)];
    }
}
// Two-bone IK in the leg's own fore-and-aft plane: puts the foot joint on `target` (model space) and tilts the foot by `footPitch`
// (+ = toe down) measured from level.
static void solveLeg(const Animal& A, Pose& P, const Leg& L, vec3 target, float footPitch) {
    vec3 pp; quat pr;
    worldOf(A, P, A.bones[size_t(L.upper)].parent, pp, pr);
    vec3 tl = glm::inverse(pr) * (target - pp);
    vec3 v = tl - (localOf(A, L.upper) + P.t[size_t(L.upper)]);
    vec3 u0 = localOf(A, L.lower), l0 = localOf(A, L.foot);
    float len1 = std::sqrt(u0.z * u0.z + u0.y * u0.y), len2 = std::sqrt(l0.z * l0.z + l0.y * l0.y);
    float d = glm::clamp(std::sqrt(v.z * v.z + v.y * v.y), std::abs(len1 - len2) + 1e-3f, len1 + len2 - 1e-4f);
    float phiV = std::atan2(v.z, -v.y);
    float alpha = std::acos(glm::clamp((len1 * len1 + d * d - len2 * len2) / (2.f * len1 * d), -1.f, 1.f));
    float phiU = phiV + L.bend * alpha;
    vec2 K(len1 * std::sin(phiU), -len1 * std::cos(phiU)), F(d * std::sin(phiV), -d * std::cos(phiV));
    float phiL = std::atan2(F.x - K.x, -(F.y - K.y));
    float aU = -(phiU - std::atan2(u0.z, -u0.y)), aL = -(phiL - std::atan2(l0.z, -l0.y));
    P.r[size_t(L.upper)] = rx(aU);
    P.r[size_t(L.lower)] = rx(aL - aU);
    P.r[size_t(L.foot)] = rx(-aL + footPitch);
}
static fmt::Clip bakeClip(const Animal& A, const char* name, int frames, const std::function<void(float phase, Pose&)>& fn) {
    fmt::Clip c;
    c.name = name;
    c.fps = 30.f;
    c.frameCount = uint32_t(frames);
    c.duration = float(frames) / c.fps;
    c.frames.resize(size_t(frames) * A.bones.size());
    for (int f = 0; f < frames; f++) {
        Pose P(A.bones.size());
        fn(float(f) / float(frames), P);
        for (size_t j = 0; j < A.bones.size(); j++) {
            fmt::JointPose& jp = c.frames[size_t(f) * A.bones.size() + j];
            jp.t = localOf(A, int(j)) + P.t[j];
            jp.r = glm::normalize(P.r[j]);
            jp.s = vec3(1.f);
        }
    }
    return c;
}
struct Gait {
    const char* name;
    float period;       // seconds per stride
    float duty;         // fraction of the stride a foot is on the ground
    float phase[4];     // when each leg lands (front left, front right, hind left, hind right), in strides
    float stance;       // metres the body travels over a planted foot
    float lift;         // foot lift in the swing
    float crouch;       // how far the body rides below its standing height
    float bob;          // vertical body movement
    int bobPerStride;
    float pitch;        // body rocking (radians), once per stride
    float nod;          // neck movement
    float tailLift;     // tail carried out behind (radians)
    float toe;          // toe-down angle in the swing
};
// Body-wide extras per species (trunk, ears, tail) are added by `extra` after the gait has placed the body and before the legs are solved.
static fmt::Clip gaitClip(const Animal& A, const Gait& g, const std::function<void(float, Pose&)>& extra) {
    const int frames = std::max(6, int(std::lround(g.period * 30.f)));
    const int hips = A.bone("Hips"), spine = A.bone("Spine"), chest = A.bone("Chest");
    return bakeClip(A, g.name, frames, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -g.crouch + g.bob * std::cos(w * float(g.bobPerStride));
        P.r[size_t(hips)] = rx(g.pitch * std::sin(w));
        P.r[size_t(spine)] = rx(-g.pitch * .9f * std::sin(w));
        P.r[size_t(chest)] = rx(-g.pitch * .5f * std::sin(w + .6f));
        extra(ph, P);
        for (int l = 0; l < 4; l++) {
            const Leg& L = A.legs[size_t(l)];
            float f = ph - g.phase[l];
            f -= std::floor(f);
            vec3 t = L.rest;
            float pitch = 0.f;
            if (f < g.duty) {
                t.z += g.stance * (.5f - f / g.duty);
            } else {
                float s = (f - g.duty) / (1.f - g.duty);
                float e = s * s * (3.f - 2.f * s);
                t.z += g.stance * (-.5f + e);
                t.y += g.lift * std::sin(kPi * s);
                pitch = g.toe * std::sin(kPi * std::min(1.f, s * 1.35f));
            }
            solveLeg(A, P, L, t, pitch);
        }
    });
}
// Standing clips keep the feet where they stand while the body moves over them.
static void plantFeet(const Animal& A, Pose& P, const float* dz = nullptr) {
    for (int l = 0; l < 4; l++) { vec3 t = A.legs[size_t(l)].rest; if (dz) t.z += dz[l]; solveLeg(A, P, A.legs[size_t(l)], t, 0.f); }
}
static void addBone(Animal& A, const char* name, const char* parent, vec3 pos) {
    int p = -1;
    if (parent) p = A.bone(parent);
    A.bones.push_back({name, p, pos});
}
static Prim cone(vec3 a, vec3 b, float ra, float rb, int joint, int part, int tag, float k = .05f, float squashX = 1.f) {
    Prim P; P.a = a; P.b = b; P.ra = ra; P.rb = rb; P.joint = joint; P.part = part; P.tag = tag; P.k = k; P.squashX = squashX; return P;
}
static Prim ell(vec3 c, vec3 rad, int joint, int part, int tag, float k = .05f) {
    Prim P; P.ellipsoid = true; P.a = P.b = c; P.rad = rad; P.joint = joint; P.part = part; P.tag = tag; P.k = k; return P;
}
static Prim striped(Prim P, vec3 dir, float period) { P.stripeDir = glm::normalize(dir); P.stripeFreq = 1.f / period; return P; }
// Adds a primitive for the left side and its mirror image for the right (joint and part given for each side).
static void both(Animal& A, Prim P, int jointR, int partR) {
    A.prims.push_back(P);
    P.a.x = -P.a.x; P.b.x = -P.b.x; P.stripeDir.x = -P.stripeDir.x; P.joint = jointR; P.part = partR;
    A.prims.push_back(P);
}
enum Part { P_BODY, P_NECK, P_HEAD, P_FL, P_FR, P_HL, P_HR, P_TAIL, P_EARL, P_EARR, P_TRUNK, P_MANE, P_TUSKL, P_TUSKR };

static void legs4(Animal& A, float fBend, float hBend) {
    A.legs = {{A.bone("UpperArm.L"), A.bone("Forearm.L"), A.bone("Paw.L"), fBend, A.bones[size_t(A.bone("Paw.L"))].pos},
              {A.bone("UpperArm.R"), A.bone("Forearm.R"), A.bone("Paw.R"), fBend, A.bones[size_t(A.bone("Paw.R"))].pos},
              {A.bone("Thigh.L"), A.bone("Shin.L"), A.bone("Foot.L"), hBend, A.bones[size_t(A.bone("Foot.L"))].pos},
              {A.bone("Thigh.R"), A.bone("Shin.R"), A.bone("Foot.R"), hBend, A.bones[size_t(A.bone("Foot.R"))].pos}};
}

// ======================================================================================= zebra ===
static Animal makeZebra() {
    Animal A;
    A.name = "Zebra";
    A.cell = .0125f;
    A.skinSigma = .035f;
    A.matFlags = fmt::kMatFur;
    addBone(A, "Hips", nullptr, {0, 1.18f, -.62f});
    addBone(A, "Spine", "Hips", {0, 1.17f, -.15f});
    addBone(A, "Chest", "Spine", {0, 1.15f, .30f});
    addBone(A, "Neck1", "Chest", {0, 1.26f, .55f});
    addBone(A, "Neck2", "Neck1", {0, 1.50f, .80f});
    addBone(A, "Head", "Neck2", {0, 1.71f, .97f});
    addBone(A, "Ear.L", "Head", {.07f, 1.80f, .95f});
    addBone(A, "Ear.R", "Head", {-.07f, 1.80f, .95f});
    addBone(A, "UpperArm.L", "Chest", {.17f, 1.02f, .42f});
    addBone(A, "Forearm.L", "UpperArm.L", {.17f, .50f, .44f});
    addBone(A, "Paw.L", "Forearm.L", {.17f, .09f, .44f});
    addBone(A, "UpperArm.R", "Chest", {-.17f, 1.02f, .42f});
    addBone(A, "Forearm.R", "UpperArm.R", {-.17f, .50f, .44f});
    addBone(A, "Paw.R", "Forearm.R", {-.17f, .09f, .44f});
    addBone(A, "Tail1", "Hips", {0, 1.22f, -.93f});
    addBone(A, "Tail2", "Tail1", {0, .98f, -1.02f});
    addBone(A, "Tail3", "Tail2", {0, .70f, -1.05f});
    addBone(A, "Thigh.L", "Hips", {.18f, 1.05f, -.66f});
    addBone(A, "Shin.L", "Thigh.L", {.18f, .55f, -.80f});
    addBone(A, "Foot.L", "Shin.L", {.18f, .09f, -.74f});
    addBone(A, "Thigh.R", "Hips", {-.18f, 1.05f, -.66f});
    addBone(A, "Shin.R", "Thigh.R", {-.18f, .55f, -.80f});
    addBone(A, "Foot.R", "Shin.R", {-.18f, .09f, -.74f});
    legs4(A, 1.f, -1.f);
    auto J = [&](const char* n) { return A.bone(n); };
    const vec3 torso(0, -.22f, 1.f), rump(0, .8f, .62f), neck(0, .72f, .69f), face(0, -.60f, .80f), up(0, 1, 0);
    auto& P = A.prims;
    // Torso
    P.push_back(striped(ell({0, 1.13f, -.62f}, {.275f, .30f, .36f}, J("Hips"), P_BODY, T_BODY, .10f), rump, .125f));
    P.push_back(striped(cone({0, 1.05f, -.40f}, {0, 1.03f, .18f}, .305f, .315f, J("Spine"), P_BODY, T_BODY, .10f, .9f), torso, .118f));
    P.push_back(striped(ell({0, 1.08f, .36f}, {.25f, .33f, .30f}, J("Chest"), P_BODY, T_BODY, .10f), torso, .112f));
    P.push_back(striped(ell({0, 1.29f, .28f}, {.10f, .10f, .20f}, J("Chest"), P_BODY, T_BODY, .08f), torso, .112f));
    // Neck, crest of the mane
    P.push_back(striped(cone({0, 1.20f, .50f}, {0, 1.50f, .80f}, .205f, .135f, J("Neck1"), P_NECK, T_BODY, .09f, .62f), neck, .088f));
    P.push_back(striped(cone({0, 1.50f, .80f}, {0, 1.69f, .97f}, .135f, .115f, J("Neck2"), P_NECK, T_BODY, .07f, .68f), neck, .08f));
    P.push_back(striped(cone({0, 1.40f, .44f}, {0, 1.68f, .76f}, .075f, .07f, J("Neck1"), P_NECK, T_MANE, .03f, .36f), neck, .088f));
    P.push_back(striped(cone({0, 1.68f, .76f}, {0, 1.86f, .93f}, .07f, .05f, J("Neck2"), P_NECK, T_MANE, .03f, .36f), neck, .08f));
    // Head
    P.push_back(striped(ell({0, 1.68f, 1.05f}, {.105f, .13f, .15f}, J("Head"), P_HEAD, T_HEAD, .05f), face, .042f));
    P.push_back(striped(ell({0, 1.56f, 1.08f}, {.088f, .115f, .12f}, J("Head"), P_HEAD, T_HEAD, .05f), face, .042f));
    P.push_back(striped(cone({0, 1.63f, 1.11f}, {0, 1.44f, 1.37f}, .10f, .07f, J("Head"), P_HEAD, T_HEAD, .05f, .82f), face, .04f));
    P.push_back(ell({0, 1.405f, 1.42f}, {.066f, .07f, .068f}, J("Head"), P_HEAD, T_MUZZLE, .04f));
    both(A, ell({.089f, 1.665f, 1.135f}, {.021f, .021f, .021f}, J("Head"), P_HEAD, T_EYE, .006f), J("Head"), P_HEAD);
    both(A, striped(ell({.078f, 1.865f, .975f}, {.03f, .085f, .042f}, J("Ear.L"), P_EARL, T_EAR, .02f), up, .075f), J("Ear.R"), P_EARR);
    // Front legs
    both(A, striped(ell({.18f, 1.00f, .40f}, {.105f, .25f, .165f}, J("UpperArm.L"), P_FL, T_LEG, .08f), vec3(0, 1, .35f), .095f), J("UpperArm.R"), P_FR);
    both(A, striped(cone({.17f, .98f, .42f}, {.17f, .50f, .44f}, .085f, .05f, J("UpperArm.L"), P_FL, T_LEG, .05f), vec3(0, 1, .1f), .07f), J("UpperArm.R"), P_FR);
    both(A, striped(ell({.17f, .50f, .445f}, {.052f, .06f, .056f}, J("Forearm.L"), P_FL, T_LEG, .03f), up, .052f), J("Forearm.R"), P_FR);
    both(A, striped(cone({.17f, .50f, .44f}, {.17f, .13f, .44f}, .041f, .037f, J("Forearm.L"), P_FL, T_LEG, .03f), up, .052f), J("Forearm.R"), P_FR);
    both(A, striped(ell({.17f, .115f, .44f}, {.047f, .05f, .05f}, J("Paw.L"), P_FL, T_LEG, .025f), up, .052f), J("Paw.R"), P_FR);
    both(A, cone({.17f, .04f, .44f}, {.17f, .035f, .475f}, .052f, .05f, J("Paw.L"), P_FL, T_HOOF, .02f), J("Paw.R"), P_FR);
    // Hind legs
    both(A, striped(ell({.165f, 1.00f, -.62f}, {.13f, .30f, .24f}, J("Thigh.L"), P_HL, T_LEG, .09f), vec3(0, .9f, .45f), .12f), J("Thigh.R"), P_HR);
    both(A, striped(cone({.18f, .95f, -.66f}, {.18f, .55f, -.80f}, .10f, .055f, J("Thigh.L"), P_HL, T_LEG, .06f), vec3(0, 1, .2f), .078f), J("Thigh.R"), P_HR);
    both(A, striped(ell({.18f, .55f, -.80f}, {.054f, .062f, .06f}, J("Shin.L"), P_HL, T_LEG, .03f), up, .052f), J("Shin.R"), P_HR);
    both(A, striped(cone({.18f, .55f, -.80f}, {.18f, .13f, -.745f}, .044f, .039f, J("Shin.L"), P_HL, T_LEG, .03f), up, .052f), J("Shin.R"), P_HR);
    both(A, striped(ell({.18f, .115f, -.745f}, {.047f, .05f, .05f}, J("Foot.L"), P_HL, T_LEG, .025f), up, .052f), J("Foot.R"), P_HR);
    both(A, cone({.18f, .04f, -.745f}, {.18f, .035f, -.71f}, .052f, .05f, J("Foot.L"), P_HL, T_HOOF, .02f), J("Foot.R"), P_HR);
    // Tail
    P.push_back(striped(cone({0, 1.22f, -.93f}, {0, .98f, -1.02f}, .042f, .03f, J("Tail1"), P_TAIL, T_TAIL, .03f), up, .05f));
    P.push_back(striped(cone({0, .98f, -1.02f}, {0, .70f, -1.05f}, .03f, .027f, J("Tail2"), P_TAIL, T_TAIL, .02f), up, .05f));
    P.push_back(ell({0, .57f, -1.06f}, {.045f, .16f, .045f}, J("Tail3"), P_TAIL, T_TUFT, .02f));
    chainStripes(A, .05f);

    A.shade = [](const Animal&, vec3 p, vec3 n, const float* w, float stripe, vec3& rgb, float& rough) {
        const vec3 white(.925f, .90f, .835f), black(.185f, .16f, .15f);
        vec3 q(std::abs(p.x), p.y, p.z);
        float ph = stripe + .22f * (fbm(q * 3.1f, 3) - .5f) + .05f * (fbm(q * 11.f, 2) - .5f);
        float s = std::sin(2.f * kPi * ph);
        float band = sstep(-.18f, .18f, s + .12f);                       // a little more white than black
        vec3 c = glm::mix(black, white, band);
        c = glm::mix(c, c * vec3(.93f, .9f, .84f), sstep(.5f, .0f, p.y) * .5f);   // dust on the lower legs
        c *= .96f + .08f * fbm(q * 23.f, 2);
        c = glm::mix(c, vec3(.16f, .135f, .125f), sstep(.25f, .7f, w[T_MUZZLE]));
        c = glm::mix(c, glm::mix(black, c, .25f), sstep(.3f, .8f, w[T_MANE]) * sstep(1.52f, 1.9f, p.y + .25f * (.5f - band)));
        c = glm::mix(c, vec3(.12f, .105f, .10f), sstep(.3f, .7f, w[T_TUFT]));
        c = glm::mix(c, vec3(.105f, .10f, .095f), sstep(.35f, .7f, w[T_HOOF]));
        c = glm::mix(c, vec3(.035f, .03f, .03f), sstep(.3f, .6f, w[T_EYE]));
        rough = glm::mix(.86f, .45f, sstep(.35f, .7f, w[T_HOOF]));
        rough = glm::mix(rough, .14f, sstep(.3f, .6f, w[T_EYE]));
        (void)n;
        rgb = c;
    };
    A.bump = [](const Animal&, vec3 p, const float*) { return .0012f * fbm(vec3(std::abs(p.x), p.y, p.z) * 14.f, 3); };
    return A;
}
static void zebraClips(const Animal& A, fmt::Model& m) {
    const int n1 = A.bone("Neck1"), n2 = A.bone("Neck2"), head = A.bone("Head"), t1 = A.bone("Tail1"), t2 = A.bone("Tail2"), t3 = A.bone("Tail3"), eL = A.bone("Ear.L"), eR = A.bone("Ear.R"),
              hips = A.bone("Hips"), chest = A.bone("Chest"), spine = A.bone("Spine");
    auto tail = [=](Pose& P, float sway, float lift) {
        P.r[size_t(t1)] = rz(sway) * rx(lift); P.r[size_t(t2)] = rz(sway * .8f) * rx(lift * .4f); P.r[size_t(t3)] = rz(sway * .6f);
    };
    m.clips.push_back(bakeClip(A, "Idle", 120, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.012f + .004f * std::sin(w * 2.f);
        P.r[size_t(chest)] = rx(.012f * std::sin(w * 2.f));
        P.r[size_t(n1)] = ry(.07f * std::sin(w)) * rx(.03f * std::sin(w * 2.f + .5f));
        P.r[size_t(head)] = ry(.06f * std::sin(w + .4f)) * rx(.03f * std::sin(w * 3.f));
        float flick = std::pow(std::max(0.f, std::sin(w * 3.f)), 12.f);
        P.r[size_t(eL)] = ry(.5f * flick) * rx(-.2f * flick);
        P.r[size_t(eR)] = ry(-.35f * std::pow(std::max(0.f, std::sin(w * 2.f + 1.f)), 12.f));
        tail(P, .32f * std::sin(w * 2.f) * (.5f + .5f * std::sin(w)), .06f);
        plantFeet(A, P);
    }));
    auto move = [&](float nod, float tailLift, float tailSway, int beats) {
        return [=, &A](float ph, Pose& P) {
            const float w = 2.f * kPi * ph;
            P.r[size_t(n1)] = rx(nod * std::sin(w * float(beats)) + nod * .6f);
            P.r[size_t(n2)] = rx(-nod * .5f * std::sin(w * float(beats) + .4f));
            P.r[size_t(head)] = rx(nod * .5f * std::sin(w * float(beats) + .9f));
            P.r[size_t(eL)] = rx(-.25f * tailLift); P.r[size_t(eR)] = rx(-.25f * tailLift);
            P.r[size_t(t1)] = rz(tailSway * std::sin(w)) * rx(tailLift); P.r[size_t(t2)] = rz(tailSway * std::sin(w - .6f)) * rx(tailLift * .5f); P.r[size_t(t3)] = rz(tailSway * std::sin(w - 1.2f)) * rx(tailLift * .3f);
            (void)A;
        };
    };
    m.clips.push_back(gaitClip(A, {"Walk", .84f, .62f, {.25f, .75f, 0.f, .5f}, .64f, .075f, .055f, .012f, 2, .008f, .045f, .05f, .5f}, move(.045f, .05f, .16f, 2)));
    m.clips.push_back(gaitClip(A, {"Trot", .52f, .44f, {.5f, 0.f, 0.f, .5f}, .66f, .13f, .06f, .026f, 2, .01f, .02f, .18f, .7f}, move(.02f, .18f, .1f, 2)));
    m.clips.push_back(gaitClip(A, {"Run", .44f, .27f, {.52f, .62f, 0.f, .12f}, .98f, .22f, .085f, .05f, 1, .075f, .06f, .75f, .9f}, move(.06f, .75f, .05f, 1)));
    // Grazing: the neck swings down until the muzzle is in the grass, one forefoot a little ahead of the other.
    m.clips.push_back(bakeClip(A, "Eat", 108, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.03f;
        P.r[size_t(spine)] = rx(.03f);
        P.r[size_t(chest)] = rx(.10f);
        P.r[size_t(n1)] = ry(.10f * std::sin(w)) * rx(1.12f + .03f * std::sin(w * 3.f));
        P.r[size_t(n2)] = rx(.50f + .04f * std::sin(w * 6.f));
        P.r[size_t(head)] = rx(.30f + .07f * std::sin(w * 12.f));
        P.r[size_t(eL)] = ry(.4f * std::pow(std::max(0.f, std::sin(w * 2.f)), 10.f));
        tail(P, .3f * std::sin(w * 3.f), .05f);
        const float dz[4] = {.12f, -.06f, 0.f, 0.f};
        plantFeet(A, P, dz);
    }));
}

// ======================================================================================== lion ===
static Animal makeLion() {
    Animal A;
    A.name = "Lion";
    A.cell = .0115f;
    A.skinSigma = .035f;
    A.matFlags = fmt::kMatFur;
    A.lodTris[0] = 48000;
    addBone(A, "Hips", nullptr, {0, .93f, -.55f});
    addBone(A, "Spine", "Hips", {0, .94f, -.15f});
    addBone(A, "Chest", "Spine", {0, .95f, .25f});
    addBone(A, "Neck", "Chest", {0, 1.03f, .48f});
    addBone(A, "Head", "Neck", {0, 1.14f, .72f});
    addBone(A, "Ear.L", "Head", {.10f, 1.25f, .70f});
    addBone(A, "Ear.R", "Head", {-.10f, 1.25f, .70f});
    addBone(A, "UpperArm.L", "Chest", {.15f, .80f, .33f});
    addBone(A, "Forearm.L", "UpperArm.L", {.15f, .47f, .26f});
    addBone(A, "Paw.L", "Forearm.L", {.15f, .075f, .35f});
    addBone(A, "UpperArm.R", "Chest", {-.15f, .80f, .33f});
    addBone(A, "Forearm.R", "UpperArm.R", {-.15f, .47f, .26f});
    addBone(A, "Paw.R", "Forearm.R", {-.15f, .075f, .35f});
    addBone(A, "Tail1", "Hips", {0, .96f, -.86f});
    addBone(A, "Tail2", "Tail1", {0, .72f, -1.08f});
    addBone(A, "Tail3", "Tail2", {0, .50f, -1.36f});
    addBone(A, "Tail4", "Tail3", {0, .44f, -1.64f});
    addBone(A, "Thigh.L", "Hips", {.14f, .84f, -.58f});
    addBone(A, "Shin.L", "Thigh.L", {.14f, .36f, -.78f});
    addBone(A, "Foot.L", "Shin.L", {.14f, .075f, -.70f});
    addBone(A, "Thigh.R", "Hips", {-.14f, .84f, -.58f});
    addBone(A, "Shin.R", "Thigh.R", {-.14f, .36f, -.78f});
    addBone(A, "Foot.R", "Shin.R", {-.14f, .075f, -.70f});
    legs4(A, -1.f, -1.f);
    auto J = [&](const char* n) { return A.bone(n); };
    auto& P = A.prims;
    P.push_back(ell({0, .90f, -.55f}, {.21f, .245f, .30f}, J("Hips"), P_BODY, T_BODY, .10f));
    P.push_back(cone({0, .875f, -.36f}, {0, .86f, .08f}, .215f, .245f, J("Spine"), P_BODY, T_BODY, .10f, .9f));
    P.push_back(ell({0, .88f, .25f}, {.225f, .30f, .28f}, J("Chest"), P_BODY, T_BODY, .10f));
    P.push_back(cone({0, .98f, .40f}, {0, 1.10f, .66f}, .17f, .14f, J("Neck"), P_NECK, T_BODY, .08f));
    // Head: broad skull, short deep muzzle, chin
    P.push_back(ell({0, 1.14f, .76f}, {.14f, .13f, .15f}, J("Head"), P_HEAD, T_HEAD, .05f));
    P.push_back(cone({0, 1.09f, .84f}, {0, 1.045f, .975f}, .098f, .078f, J("Head"), P_HEAD, T_HEAD, .04f, 1.05f));
    P.push_back(ell({0, 1.00f, .90f}, {.068f, .05f, .09f}, J("Head"), P_HEAD, T_HEAD, .03f));
    P.push_back(ell({0, 1.062f, 1.035f}, {.04f, .03f, .028f}, J("Head"), P_HEAD, T_MUZZLE, .02f));
    both(A, ell({.074f, 1.168f, .872f}, {.019f, .019f, .019f}, J("Head"), P_HEAD, T_EYE, .006f), J("Head"), P_HEAD);
    both(A, ell({.118f, 1.262f, .72f}, {.048f, .052f, .026f}, J("Ear.L"), P_EARL, T_EAR, .02f), J("Ear.R"), P_EARR);
    // Mane: a ruff round the neck, down the chest and over the shoulders
    auto mane = [&](vec3 c, vec3 r, int j) { Prim M = ell(c, r, j, P_MANE, T_MANE, .07f); M.rough = .045f; P.push_back(M); };
    mane({0, 1.09f, .56f}, {.255f, .29f, .24f}, J("Neck"));
    mane({0, .86f, .50f}, {.22f, .25f, .19f}, J("Chest"));
    mane({0, 1.235f, .63f}, {.17f, .13f, .15f}, J("Head"));
    mane({0, 1.04f, .34f}, {.235f, .24f, .19f}, J("Chest"));
    // Front legs
    both(A, ell({.16f, .78f, .30f}, {.10f, .22f, .15f}, J("UpperArm.L"), P_FL, T_LEG, .08f), J("UpperArm.R"), P_FR);
    both(A, cone({.15f, .80f, .33f}, {.15f, .47f, .26f}, .10f, .078f, J("UpperArm.L"), P_FL, T_LEG, .05f), J("UpperArm.R"), P_FR);
    both(A, cone({.15f, .47f, .26f}, {.15f, .13f, .34f}, .072f, .056f, J("Forearm.L"), P_FL, T_LEG, .04f), J("Forearm.R"), P_FR);
    both(A, ell({.15f, .05f, .395f}, {.07f, .052f, .10f}, J("Paw.L"), P_FL, T_HOOF, .03f), J("Paw.R"), P_FR);
    // Hind legs
    both(A, ell({.14f, .82f, -.56f}, {.12f, .26f, .22f}, J("Thigh.L"), P_HL, T_LEG, .09f), J("Thigh.R"), P_HR);
    both(A, cone({.14f, .84f, -.58f}, {.14f, .36f, -.78f}, .11f, .05f, J("Thigh.L"), P_HL, T_LEG, .06f), J("Thigh.R"), P_HR);
    both(A, cone({.14f, .36f, -.78f}, {.14f, .11f, -.715f}, .046f, .046f, J("Shin.L"), P_HL, T_LEG, .03f), J("Shin.R"), P_HR);
    both(A, ell({.14f, .05f, -.665f}, {.065f, .05f, .10f}, J("Foot.L"), P_HL, T_HOOF, .03f), J("Foot.R"), P_HR);
    // Tail with its tuft
    P.push_back(cone({0, .96f, -.86f}, {0, .72f, -1.08f}, .04f, .03f, J("Tail1"), P_TAIL, T_TAIL, .04f));
    P.push_back(cone({0, .72f, -1.08f}, {0, .50f, -1.36f}, .03f, .025f, J("Tail2"), P_TAIL, T_TAIL, .02f));
    P.push_back(cone({0, .50f, -1.36f}, {0, .44f, -1.64f}, .025f, .022f, J("Tail3"), P_TAIL, T_TAIL, .02f));
    P.push_back(ell({0, .435f, -1.70f}, {.045f, .045f, .09f}, J("Tail4"), P_TAIL, T_TUFT, .02f));

    A.shade = [](const Animal&, vec3 p, vec3 n, const float* w, float, vec3& rgb, float& rough) {
        vec3 q(std::abs(p.x), p.y, p.z);
        const vec3 tawny(.80f, .615f, .385f), pale(.90f, .80f, .615f), back(.70f, .51f, .30f);
        vec3 c = glm::mix(tawny, back, sstep(.35f, .9f, n.y));
        c = glm::mix(c, pale, sstep(-.15f, -.75f, n.y) * .85f);                           // belly, insides of the legs
        c = glm::mix(c, pale, sstep(.25f, .0f, p.y) * .4f);                               // paws
        c = glm::mix(c, pale, w[T_HEAD] * sstep(1.10f, 1.0f, p.y) * sstep(.82f, .95f, p.z) * .8f);   // muzzle and chin
        c *= .93f + .14f * fbm(q * 9.f, 3);
        float mane = sstep(.3f, .75f, w[T_MANE]);
        vec3 mcol = glm::mix(vec3(.62f, .40f, .19f), vec3(.27f, .165f, .09f), sstep(1.18f, .78f, p.y) * .75f + sstep(.62f, .34f, p.z) * .5f);
        mcol *= .8f + .4f * fbm(q * vec3(26.f, 7.f, 26.f), 3);
        c = glm::mix(c, mcol, mane);
        c = glm::mix(c, vec3(.17f, .12f, .09f), sstep(.3f, .7f, w[T_EAR]) * sstep(-.1f, -.5f, n.z) * .85f);   // dark backs to the ears
        c = glm::mix(c, vec3(.19f, .12f, .075f), sstep(.3f, .7f, w[T_TUFT]));
        c = glm::mix(c, vec3(.20f, .13f, .12f), sstep(.3f, .7f, w[T_MUZZLE]));
        c = glm::mix(c, vec3(.04f, .03f, .025f), sstep(.3f, .6f, w[T_EYE]));
        rough = glm::mix(.86f, .15f, sstep(.3f, .6f, w[T_EYE]));
        rough = glm::mix(rough, .5f, sstep(.3f, .7f, w[T_MUZZLE]));
        rgb = c;
    };
    A.bump = [](const Animal&, vec3 p, const float* w) {
        vec3 q(std::abs(p.x), p.y, p.z);
        return .001f * fbm(q * 15.f, 3) + .006f * sstep(.3f, .8f, w[T_MANE]) * ridged(q * vec3(22.f, 6.f, 22.f), 3);
    };
    return A;
}
static void lionClips(const Animal& A, fmt::Model& m) {
    const int neck = A.bone("Neck"), head = A.bone("Head"), t1 = A.bone("Tail1"), t2 = A.bone("Tail2"), t3 = A.bone("Tail3"), eL = A.bone("Ear.L"), eR = A.bone("Ear.R"), hips = A.bone("Hips"),
              chest = A.bone("Chest"), spine = A.bone("Spine");
    m.clips.push_back(bakeClip(A, "Idle", 150, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.02f + .004f * std::sin(w * 3.f);
        P.r[size_t(chest)] = rx(.012f * std::sin(w * 3.f));
        // A slow look to one side and back, as a lion surveys its ground.
        float look = .30f * std::sin(w) + .10f * std::sin(w * 2.f + 1.f);
        P.r[size_t(neck)] = ry(look * .55f) * rx(-.04f);
        P.r[size_t(head)] = ry(look * .45f) * rx(.03f * std::sin(w * 2.f));
        P.r[size_t(eL)] = ry(.4f * std::pow(std::max(0.f, std::sin(w * 2.f + .3f)), 14.f));
        P.r[size_t(eR)] = ry(-.4f * std::pow(std::max(0.f, std::sin(w * 3.f + 2.f)), 14.f));
        float flick = std::sin(w * 2.f) * (.6f + .4f * std::sin(w * 5.f));
        P.r[size_t(t1)] = rz(.10f * flick); P.r[size_t(t2)] = rz(.22f * flick); P.r[size_t(t3)] = rz(.5f * std::sin(w * 2.f - .9f)) * rx(-.25f * std::max(0.f, std::sin(w * 2.f - .9f)));
        plantFeet(A, P);
    }));
    auto move = [&](float headDown, float tailLift, float sway) {
        return [=](float ph, Pose& P) {
            const float w = 2.f * kPi * ph;
            P.r[size_t(neck)] = rx(headDown + .025f * std::sin(w * 2.f)) * ry(.03f * std::sin(w));
            P.r[size_t(head)] = rx(-headDown * .6f) * ry(-.03f * std::sin(w));
            P.r[size_t(t1)] = rz(sway * std::sin(w)) * rx(tailLift); P.r[size_t(t2)] = rz(sway * 1.4f * std::sin(w - .7f)) * rx(-tailLift * .3f); P.r[size_t(t3)] = rz(sway * 1.8f * std::sin(w - 1.4f)) * rx(-tailLift * .6f);
        };
    };
    m.clips.push_back(gaitClip(A, {"Walk", .96f, .64f, {.25f, .75f, 0.f, .5f}, .52f, .06f, .05f, .010f, 2, .012f, .03f, 0.f, .45f}, move(.16f, 0.f, .09f)));
    m.clips.push_back(gaitClip(A, {"Trot", .56f, .46f, {.5f, 0.f, 0.f, .5f}, .56f, .10f, .06f, .02f, 2, .012f, .02f, .1f, .6f}, move(.10f, .12f, .06f)));
    m.clips.push_back(gaitClip(A, {"Run", .42f, .27f, {.50f, .60f, .10f, 0.f}, .86f, .20f, .09f, .045f, 1, .11f, .05f, .5f, .9f}, move(.12f, .55f, .04f)));
    // Head down to the ground: drinking, or nosing at a scent.
    m.clips.push_back(bakeClip(A, "Eat", 120, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.05f;
        P.t[size_t(chest)].y = -.14f;
        P.r[size_t(spine)] = rx(.10f);
        P.r[size_t(chest)] = rx(.16f);
        P.r[size_t(neck)] = rx(.80f + .03f * std::sin(w * 2.f)) * ry(.05f * std::sin(w));
        P.r[size_t(head)] = rx(.42f + .05f * std::sin(w * 10.f));
        P.r[size_t(t1)] = rz(.08f * std::sin(w * 2.f)); P.r[size_t(t2)] = rz(.2f * std::sin(w * 2.f - .6f)); P.r[size_t(t3)] = rz(.4f * std::sin(w * 2.f - 1.2f));
        const float dz[4] = {.05f, -.03f, 0.f, 0.f};
        plantFeet(A, P, dz);
    }));
}

// ==================================================================================== elephant ===
static Animal makeElephant() {
    Animal A;
    A.name = "Elephant";
    A.cell = .022f;
    A.skinSigma = .075f;
    A.matFlags = 0;   // bare skin: no fur sheen
    A.lodTris[0] = 56000; A.lodTris[1] = 8000; A.lodTris[2] = 2600;
    addBone(A, "Hips", nullptr, {0, 2.42f, -1.15f});
    addBone(A, "Spine", "Hips", {0, 2.52f, -.35f});
    addBone(A, "Chest", "Spine", {0, 2.48f, .55f});
    addBone(A, "Neck", "Chest", {0, 2.55f, 1.12f});
    addBone(A, "Head", "Neck", {0, 2.72f, 1.62f});
    addBone(A, "Ear.L", "Head", {.47f, 2.86f, 1.52f});
    addBone(A, "Ear.R", "Head", {-.47f, 2.86f, 1.52f});
    addBone(A, "Trunk1", "Head", {0, 2.30f, 2.18f});
    addBone(A, "Trunk2", "Trunk1", {0, 1.86f, 2.36f});
    addBone(A, "Trunk3", "Trunk2", {0, 1.42f, 2.42f});
    addBone(A, "Trunk4", "Trunk3", {0, 1.02f, 2.40f});
    addBone(A, "Trunk5", "Trunk4", {0, .70f, 2.34f});
    addBone(A, "UpperArm.L", "Chest", {.50f, 2.00f, .76f});
    addBone(A, "Forearm.L", "UpperArm.L", {.50f, 1.04f, .82f});
    addBone(A, "Paw.L", "Forearm.L", {.50f, .13f, .78f});
    addBone(A, "UpperArm.R", "Chest", {-.50f, 2.00f, .76f});
    addBone(A, "Forearm.R", "UpperArm.R", {-.50f, 1.04f, .82f});
    addBone(A, "Paw.R", "Forearm.R", {-.50f, .13f, .78f});
    addBone(A, "Tail1", "Hips", {0, 2.40f, -1.86f});
    addBone(A, "Tail2", "Tail1", {0, 1.86f, -2.00f});
    addBone(A, "Tail3", "Tail2", {0, 1.34f, -2.04f});
    addBone(A, "Thigh.L", "Hips", {.48f, 2.00f, -1.20f});
    addBone(A, "Shin.L", "Thigh.L", {.48f, 1.06f, -1.12f});
    addBone(A, "Foot.L", "Shin.L", {.48f, .13f, -1.18f});
    addBone(A, "Thigh.R", "Hips", {-.48f, 2.00f, -1.20f});
    addBone(A, "Shin.R", "Thigh.R", {-.48f, 1.06f, -1.12f});
    addBone(A, "Foot.R", "Shin.R", {-.48f, .13f, -1.18f});
    legs4(A, 1.f, 1.f);
    auto J = [&](const char* n) { return A.bone(n); };
    auto& P = A.prims;
    // Body: high hips, a long barrel with the back falling towards the shoulders, deep chest
    P.push_back(ell({0, 2.30f, -1.15f}, {.76f, .86f, .82f}, J("Hips"), P_BODY, T_BODY, .25f));
    P.push_back(cone({0, 2.20f, -.72f}, {0, 2.14f, .32f}, .90f, .86f, J("Spine"), P_BODY, T_BODY, .25f, .9f));
    P.push_back(ell({0, 2.18f, .60f}, {.72f, .90f, .72f}, J("Chest"), P_BODY, T_BODY, .25f));
    P.push_back(cone({0, 2.42f, .95f}, {0, 2.58f, 1.42f}, .56f, .50f, J("Neck"), P_NECK, T_BODY, .2f));
    // Head: domed skull, the face running down into the trunk, lower jaw
    P.push_back(ell({0, 2.72f, 1.64f}, {.45f, .52f, .50f}, J("Head"), P_HEAD, T_HEAD, .14f));
    P.push_back(ell({0, 2.96f, 1.68f}, {.34f, .28f, .32f}, J("Head"), P_HEAD, T_HEAD, .12f));
    P.push_back(cone({0, 2.60f, 1.92f}, {0, 2.30f, 2.18f}, .31f, .225f, J("Head"), P_HEAD, T_HEAD, .12f));
    P.push_back(ell({0, 2.17f, 1.74f}, {.21f, .19f, .30f}, J("Head"), P_HEAD, T_HEAD, .08f));
    both(A, ell({.365f, 2.70f, 1.985f}, {.036f, .036f, .036f}, J("Head"), P_HEAD, T_EYE, .012f), J("Head"), P_HEAD);
    // Ears: broad thin flaps lying back along the neck and shoulder
    both(A, ell({.66f, 2.52f, 1.30f}, {.034f, .72f, .58f}, J("Ear.L"), P_EARL, T_EAR, .05f), J("Ear.R"), P_EARR);
    both(A, ell({.55f, 2.78f, 1.48f}, {.07f, .30f, .22f}, J("Ear.L"), P_EARL, T_EAR, .06f), J("Ear.R"), P_EARR);
    // Trunk
    P.push_back(cone({0, 2.30f, 2.18f}, {0, 1.86f, 2.36f}, .225f, .185f, J("Trunk1"), P_TRUNK, T_TRUNK, .08f));
    P.push_back(cone({0, 1.86f, 2.36f}, {0, 1.42f, 2.42f}, .185f, .15f, J("Trunk2"), P_TRUNK, T_TRUNK, .05f));
    P.push_back(cone({0, 1.42f, 2.42f}, {0, 1.02f, 2.40f}, .15f, .12f, J("Trunk3"), P_TRUNK, T_TRUNK, .05f));
    P.push_back(cone({0, 1.02f, 2.40f}, {0, .70f, 2.34f}, .12f, .10f, J("Trunk4"), P_TRUNK, T_TRUNK, .04f));
    P.push_back(cone({0, .70f, 2.34f}, {0, .52f, 2.29f}, .10f, .085f, J("Trunk5"), P_TRUNK, T_TRUNK, .04f));
    // Tusks
    both(A, cone({.25f, 2.24f, 2.02f}, {.33f, 1.92f, 2.34f}, .075f, .055f, J("Head"), P_TUSKL, T_TUSK, .02f), J("Head"), P_TUSKR);
    both(A, cone({.33f, 1.92f, 2.34f}, {.37f, 1.80f, 2.66f}, .055f, .028f, J("Head"), P_TUSKL, T_TUSK, .02f), J("Head"), P_TUSKR);
    // Legs: columns, with broad round feet
    both(A, cone({.50f, 2.06f, .76f}, {.50f, 1.04f, .82f}, .31f, .25f, J("UpperArm.L"), P_FL, T_LEG, .18f), J("UpperArm.R"), P_FR);
    both(A, cone({.50f, 1.04f, .82f}, {.50f, .30f, .79f}, .25f, .255f, J("Forearm.L"), P_FL, T_LEG, .08f), J("Forearm.R"), P_FR);
    both(A, ell({.50f, .15f, .80f}, {.285f, .17f, .31f}, J("Paw.L"), P_FL, T_HOOF, .07f), J("Paw.R"), P_FR);
    both(A, cone({.48f, 2.06f, -1.20f}, {.48f, 1.06f, -1.12f}, .35f, .255f, J("Thigh.L"), P_HL, T_LEG, .18f), J("Thigh.R"), P_HR);
    both(A, cone({.48f, 1.06f, -1.12f}, {.48f, .30f, -1.17f}, .255f, .25f, J("Shin.L"), P_HL, T_LEG, .08f), J("Shin.R"), P_HR);
    both(A, ell({.48f, .15f, -1.16f}, {.27f, .17f, .29f}, J("Foot.L"), P_HL, T_HOOF, .07f), J("Foot.R"), P_HR);
    // Tail
    P.push_back(cone({0, 2.40f, -1.86f}, {0, 1.86f, -2.00f}, .09f, .05f, J("Tail1"), P_TAIL, T_TAIL, .08f));
    P.push_back(cone({0, 1.86f, -2.00f}, {0, 1.34f, -2.04f}, .05f, .036f, J("Tail2"), P_TAIL, T_TAIL, .03f));
    P.push_back(ell({0, 1.16f, -2.05f}, {.05f, .20f, .05f}, J("Tail3"), P_TAIL, T_TUFT, .03f));

    A.bump = [](const Animal&, vec3 p, const float* w) {
        vec3 q(std::abs(p.x), p.y, p.z);
        float skin = 1.f - sstep(.3f, .7f, w[T_TUSK]) - sstep(.3f, .6f, w[T_EYE]);
        float h = .010f * ridged(q * 5.5f, 4) + .004f * ridged(q * 19.f, 3);
        h += .006f * sstep(.3f, .8f, w[T_TRUNK]) * (.5f + .5f * std::sin(p.y * 62.f + 3.f * fbm(q * 4.f, 2)));     // rings round the trunk
        h += .004f * sstep(.3f, .8f, w[T_EAR]) * ridged(q * vec3(3.f, 14.f, 9.f), 3);                                // veins in the ears
        return h * std::max(skin, 0.f);
    };
    A.shade = [](const Animal& S, vec3 p, vec3 n, const float* w, float, vec3& rgb, float& rough) {
        vec3 q(std::abs(p.x), p.y, p.z);
        const vec3 grey(.50f, .47f, .435f), dust(.60f, .535f, .455f), earth(.56f, .45f, .36f);
        vec3 c = grey * (.86f + .28f * fbm(q * 2.2f, 4));
        c = glm::mix(c, dust, sstep(.2f, .85f, n.y) * .55f);                               // dust settles on the back and the head
        c = glm::mix(c, earth, sstep(1.0f, .15f, p.y) * .5f);                              // dried mud on the legs
        float crease = S.bump(S, p, w) / .014f;                                            // darker in the folds of the skin
        c *= .74f + .34f * glm::clamp(crease, 0.f, 1.f);
        c = glm::mix(c, c * vec3(.86f, .82f, .82f), sstep(.3f, .8f, w[T_EAR]) * .5f);
        c = glm::mix(c, vec3(.72f, .68f, .58f), sstep(.5f, .9f, w[T_HOOF]) * sstep(.14f, .02f, p.y) * sstep(.55f, .9f, std::abs(n.z) + .3f * std::abs(n.x)) * .6f);   // toenails
        c = glm::mix(c, vec3(.90f, .86f, .74f) * (.94f + .08f * fbm(q * 30.f, 2)), sstep(.35f, .7f, w[T_TUSK]));
        c = glm::mix(c, vec3(.16f, .14f, .13f), sstep(.3f, .7f, w[T_TUFT]));
        c = glm::mix(c, vec3(.045f, .035f, .03f), sstep(.3f, .6f, w[T_EYE]));
        rough = glm::mix(.93f, .38f, sstep(.35f, .7f, w[T_TUSK]));
        rough = glm::mix(rough, .15f, sstep(.3f, .6f, w[T_EYE]));
        rgb = c;
    };
    return A;
}
static void elephantClips(const Animal& A, fmt::Model& m) {
    const int neck = A.bone("Neck"), head = A.bone("Head"), t1 = A.bone("Tail1"), t2 = A.bone("Tail2"), eL = A.bone("Ear.L"), eR = A.bone("Ear.R"), hips = A.bone("Hips"), chest = A.bone("Chest");
    const int tr[5] = {A.bone("Trunk1"), A.bone("Trunk2"), A.bone("Trunk3"), A.bone("Trunk4"), A.bone("Trunk5")};
    // The ears swing out from the head on a near-vertical hinge; the trunk sways as a chain, each joint a little behind the last.
    auto ears = [=](Pose& P, float open) { P.r[size_t(eL)] = ry(open); P.r[size_t(eR)] = ry(-open); };
    auto trunkSway = [=](Pose& P, float w, float side, float fore) {
        for (int i = 0; i < 5; i++) P.r[size_t(tr[i])] = rz(side * std::sin(w - .55f * float(i))) * rx(fore * std::sin(w * 2.f - .5f * float(i)));
    };
    m.clips.push_back(bakeClip(A, "Idle", 180, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.03f + .006f * std::sin(w * 2.f);
        P.t[size_t(hips)].x = .02f * std::sin(w);
        P.r[size_t(neck)] = ry(.05f * std::sin(w)) * rx(.02f * std::sin(w * 2.f));
        P.r[size_t(head)] = ry(.05f * std::sin(w + .5f));
        float flap = .5f - .5f * std::cos(w * 3.f);
        ears(P, .10f + .55f * flap * flap);
        trunkSway(P, w, .07f, .05f);
        P.r[size_t(t1)] = rz(.30f * std::sin(w * 3.f)) * rx(.05f); P.r[size_t(t2)] = rz(.35f * std::sin(w * 3.f - .7f));
        plantFeet(A, P);
    }));
    auto move = [=](float earOpen, float trunkCurl, float sway) {
        return [=](float ph, Pose& P) {
            const float w = 2.f * kPi * ph;
            P.r[size_t(neck)] = rx(.03f * std::sin(w * 2.f));
            P.r[size_t(head)] = rx(.025f * std::sin(w * 2.f + .8f)) * ry(.03f * std::sin(w));
            ears(P, earOpen + .12f * std::sin(w * 2.f));
            for (int i = 0; i < 5; i++) P.r[size_t(tr[i])] = rz(sway * std::sin(w - .5f * float(i))) * rx(trunkCurl * (i == 0 ? -.4f : 1.f) + .04f * std::sin(w * 2.f - .5f * float(i)));
            P.r[size_t(t1)] = rz(.2f * std::sin(w)) * rx(.08f + trunkCurl * .6f); P.r[size_t(t2)] = rz(.25f * std::sin(w - .7f));
        };
    };
    // Elephants do not trot or gallop: they walk, and when hurried they walk faster with shorter contact.
    m.clips.push_back(gaitClip(A, {"Walk", 1.60f, .68f, {.25f, .75f, 0.f, .5f}, 1.16f, .13f, .09f, .02f, 2, .008f, .03f, 0.f, .25f}, move(.12f, 0.f, .06f)));
    m.clips.push_back(gaitClip(A, {"Trot", 1.06f, .58f, {.20f, .70f, 0.f, .5f}, 1.22f, .18f, .10f, .03f, 2, .010f, .03f, 0.f, .3f}, move(.35f, .06f, .04f)));
    m.clips.push_back(gaitClip(A, {"Run", .76f, .50f, {.16f, .66f, 0.f, .5f}, 1.28f, .24f, .11f, .045f, 2, .014f, .03f, 0.f, .35f}, move(.75f, .16f, .03f)));
    // Feeding: the trunk reaches down into the grass, gathers, curls up to the mouth, and goes down again.
    m.clips.push_back(bakeClip(A, "Eat", 180, [&](float ph, Pose& P) {
        const float w = 2.f * kPi * ph;
        P.t[size_t(hips)].y = -.03f;
        P.r[size_t(chest)] = rx(.02f);
        float up = sstep(.38f, .56f, ph) * (1.f - sstep(.80f, .97f, ph));   // 0 trunk down, 1 trunk at the mouth
        float gather = sstep(.05f, .25f, ph) * (1.f - sstep(.30f, .40f, ph));
        P.r[size_t(neck)] = rx(.07f - .05f * up);
        P.r[size_t(head)] = rx(.10f - .13f * up + .02f * std::sin(w * 9.f) * up) * ry(.04f * std::sin(w));
        const float down[5] = {-.16f, -.05f, .10f, .20f, .30f}, mouth[5] = {.28f, .62f, .78f, .80f, .62f};
        for (int i = 0; i < 5; i++) P.r[size_t(tr[i])] = rx(glm::mix(down[i] + gather * (i >= 3 ? .5f : .0f), mouth[i], up)) * rz(.05f * std::sin(w * 2.f - .4f * float(i)) * (1.f - up));
        ears(P, .12f + .30f * (.5f - .5f * std::cos(w * 2.f)));
        P.r[size_t(t1)] = rz(.25f * std::sin(w * 4.f)); P.r[size_t(t2)] = rz(.3f * std::sin(w * 4.f - .7f));
        plantFeet(A, P);
    }));
}

static bool cookOne(Animal A, void (*clips)(const Animal&, fmt::Model&)) {
    fmt::Model model;
    buildAnimal(A, model);
    clips(A, model);
    finishBounds(model);
    fs::create_directories(gOut / "models");
    bool ok = fmt::saveModel((gOut / "models" / (A.name + ".wlm")).string(), model);
    std::cout << "  " << A.name << ": joints=" << model.joints.size() << " clips=" << model.clips.size() << " bounds=(" << model.boundsMax.x - model.boundsMin.x << "," << model.boundsMax.y - model.boundsMin.y << ","
              << model.boundsMax.z - model.boundsMin.z << ") minY=" << model.boundsMin.y << "\n";
    return ok;
}

static bool cookSafari(const std::string& only) {
    bool ok = true;
    if (only.empty() || only == "Elephant") ok &= cookOne(makeElephant(), elephantClips);
    if (only.empty() || only == "Lion") ok &= cookOne(makeLion(), lionClips);
    if (only.empty() || only == "Zebra") ok &= cookOne(makeZebra(), zebraClips);
    return ok;
}

}  // namespace safari
