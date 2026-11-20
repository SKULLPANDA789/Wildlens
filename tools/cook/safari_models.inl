// The plains zebra (the only animal still made here: the elephant is a cooked glTF, the lion was removed on 2026-11-17).
//
// The body is NOT authored in code any more. tools/zebra (Python) builds it from the side-on silhouette of a mounted specimen photographed
// by the Auckland Museum (accession LM392, CC BY 2.0): a rounded solid per zone (torso with neck, head, mane and tail; the four legs, each
// pair built once and placed left and right of the midline so the legs move independently; two ears), with the specimen's own coat,
// stripes, eye and nostril as the colour map, and skin weights for the skeleton below. This file reads those files and keeps what is code:
// the skeleton (Zebra_rig.txt, the file the weights were computed from), the two-bone leg IK, and the gait clips (idle, walk, trot, run, eat).
//
// Conventions as in the other animal assets: metres, Y up, the animal faces +Z, +X is its left side, hooves stand on y = 0.
// Joint names follow the existing rigs (Hips, Spine, Chest, Neck, Head, UpperArm/Forearm/Paw, Thigh/Shin/Foot, Tail, Ear) so the runtime
// finds the head, the neck and the feet the same way. Everything is deterministic: the same inputs give the same files.
#include <fstream>
#include <sstream>

namespace safari {

constexpr float kPi = 3.14159265358979f;

struct Bone { std::string name; int parent; vec3 pos; };
struct Leg { int upper, lower, foot; float bend; vec3 rest; };   // bend +1: the middle joint folds forward, -1: backward
struct Animal {
    std::string name;
    std::vector<Bone> bones;
    std::vector<Leg> legs;      // order: front left, front right, hind left, hind right
    uint32_t matFlags = 0;
    int bone(const char* n) const { for (size_t i = 0; i < bones.size(); i++) if (bones[i].name == n) return int(i); std::cerr << "safari: no bone " << n << "\n"; std::exit(3); }
};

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

static void legs4(Animal& A, float fBend, float hBend) {
    A.legs = {{A.bone("UpperArm.L"), A.bone("Forearm.L"), A.bone("Paw.L"), fBend, A.bones[size_t(A.bone("Paw.L"))].pos},
              {A.bone("UpperArm.R"), A.bone("Forearm.R"), A.bone("Paw.R"), fBend, A.bones[size_t(A.bone("Paw.R"))].pos},
              {A.bone("Thigh.L"), A.bone("Shin.L"), A.bone("Foot.L"), hBend, A.bones[size_t(A.bone("Foot.L"))].pos},
              {A.bone("Thigh.R"), A.bone("Shin.R"), A.bone("Foot.R"), hBend, A.bones[size_t(A.bone("Foot.R"))].pos}};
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
        // The shoulders dip, the neck drops steeply and the head hangs from the poll, the muzzle in the grass ahead of the forefeet.
        P.t[size_t(hips)].y = -.04f;
        P.r[size_t(spine)] = rx(.04f);
        P.r[size_t(chest)] = rx(.17f);
        P.r[size_t(n1)] = ry(.10f * std::sin(w)) * rx(1.24f + .03f * std::sin(w * 3.f));
        P.r[size_t(n2)] = rx(.02f + .04f * std::sin(w * 6.f));
        P.r[size_t(head)] = rx(-.55f + .06f * std::sin(w * 12.f));
        P.r[size_t(eL)] = ry(.4f * std::pow(std::max(0.f, std::sin(w * 2.f)), 10.f));
        tail(P, .3f * std::sin(w * 3.f), .05f);
        const float dz[4] = {.16f, -.08f, 0.f, 0.f};
        plantFeet(A, P, dz);
    }));
}

// ======================================================================================= zebra ===
static Animal makeZebra() {
    Animal A;
    A.name = "Zebra";
    A.matFlags = fmt::kMatFur;
    const fs::path rig = gSrc / "animals" / "zebra" / "Zebra_rig.txt";
    std::ifstream in(rig);
    if (!in) { std::cerr << "safari: cannot read " << rig << " (tools/zebra/make_zebra.ps1 makes it)\n"; std::exit(3); }
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("bone ", 0) != 0) continue;
        std::istringstream ss(line.substr(5));
        std::string name, parent;
        float x = 0, y = 0, z = 0;
        ss >> name >> parent >> x >> y >> z;
        addBone(A, name.c_str(), parent == "-" ? nullptr : parent.c_str(), {x, y, z});
    }
    legs4(A, 1.f, -1.f);
    return A;
}

// Reads Zebra_body.bin: the mesh with its skin weights (see tools/zebra/finish_zebra.py), then the three levels of detail, the textures,
// and the skeleton.
static bool buildZebraBody(const Animal& A, fmt::Model& model) {
    const fs::path dir = gSrc / "animals" / "zebra";
    FILE* f = fopen((dir / "Zebra_body.bin").string().c_str(), "rb");
    if (!f) { std::cerr << "safari: cannot read " << dir / "Zebra_body.bin" << "\n"; return false; }
    char magic[4] = {};
    uint32_t nV = 0, nT = 0, version = 0;
    bool ok = fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "ZEBM", 4) == 0 && fread(&nV, 4, 1, f) == 1 && fread(&nT, 4, 1, f) == 1 && fread(&version, 4, 1, f) == 1;
    if (!ok) { std::cerr << "safari: bad Zebra_body.bin\n"; fclose(f); return false; }
    std::vector<float> P(size_t(nV) * 3), N(size_t(nV) * 3), UV(size_t(nV) * 2);
    std::vector<uint8_t> J(size_t(nV) * 4), W(size_t(nV) * 4);
    std::vector<uint32_t> idx(size_t(nT) * 3);
    ok = fread(P.data(), 4, P.size(), f) == P.size() && fread(N.data(), 4, N.size(), f) == N.size() && fread(UV.data(), 4, UV.size(), f) == UV.size() &&
         fread(J.data(), 1, J.size(), f) == J.size() && fread(W.data(), 1, W.size(), f) == W.size() && fread(idx.data(), 4, idx.size(), f) == idx.size();
    fclose(f);
    if (!ok) { std::cerr << "safari: Zebra_body.bin is truncated\n"; return false; }
    std::vector<RawVertex> verts(nV);
    for (uint32_t i = 0; i < nV; i++) {
        RawVertex& v = verts[i];
        v.pos = vec3(P[i * 3], P[i * 3 + 1], P[i * 3 + 2]);
        v.nor = glm::normalize(vec3(N[i * 3], N[i * 3 + 1], N[i * 3 + 2]));
        v.uv = vec2(UV[i * 2], UV[i * 2 + 1]);
        for (int k = 0; k < 4; k++) { v.j[k] = J[i * 4 + k]; v.w[k] = W[i * 4 + k]; }
    }
    computeTangentsIfMissing(verts, idx);
    std::cout << "  Zebra: body " << nV << " vertices, " << nT << " triangles, " << A.bones.size() << " joints\n";
    std::vector<std::vector<uint32_t>> perMat{idx};
    buildLods(model, verts, perMat, {.24f, .055f, .015f});
    for (const auto& l : model.lods) { size_t tris = 0; for (const auto& s : l.subs) tris += s.indexCount / 3; std::cout << "    lod: " << tris << " triangles\n"; }
    for (const auto& v : verts) model.vertices.push_back(toFinal(v));
    fmt::Material mat;
    mat.name = "skin";
    mat.base = A.name + "_skin_c"; mat.normal = A.name + "_skin_n"; mat.orm = A.name + "_skin_o";
    mat.rough = 1.f; mat.metal = 0.f; mat.flags = A.matFlags;
    auto tex = [&](const char* file, const std::string& outName, TexKind kind, int maxSize) {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load((dir / file).string().c_str(), &w, &h, &n, 4);
        if (!px) { std::cerr << "safari: cannot read " << dir / file << "\n"; return false; }
        std::vector<uint8_t> v(px, px + size_t(w) * size_t(h) * 4);
        stbi_image_free(px);
        return writeTexture(gOut / "tex" / (outName + ".wlt"), std::move(v), w, h, kind, maxSize);
    };
    ok = tex("Zebra_base.png", mat.base, TexKind::ColorSrgb, 2048);
    ok &= tex("Zebra_normal.png", mat.normal, TexKind::Normal, 1024);
    ok &= tex("Zebra_orm.png", mat.orm, TexKind::Linear, 512);
    model.materials.push_back(mat);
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
    return ok;
}

static bool cookZebra() {
    Animal A = makeZebra();
    fmt::Model model;
    if (!buildZebraBody(A, model)) return false;
    zebraClips(A, model);
    finishBounds(model);
    fs::create_directories(gOut / "models");
    bool ok = fmt::saveModel((gOut / "models" / (A.name + ".wlm")).string(), model);
    std::cout << "  " << A.name << ": joints=" << model.joints.size() << " clips=" << model.clips.size() << " bounds=(" << model.boundsMax.x - model.boundsMin.x << "," << model.boundsMax.y - model.boundsMin.y << ","
              << model.boundsMax.z - model.boundsMin.z << ") minY=" << model.boundsMin.y << "\n";
    return ok;
}

static bool cookSafari(const std::string& only) {
    bool ok = true;
    if (only.empty() || only == "Zebra") ok &= cookZebra();
    return ok;
}

}  // namespace safari
