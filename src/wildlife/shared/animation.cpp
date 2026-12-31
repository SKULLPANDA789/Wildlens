#include "wildlife/shared/animation.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "core/log.hpp"

namespace wl::wildlife {

using glm::mat4; using glm::quat; using glm::vec3;

static std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(c));
    return s;
}

int RigInfo::findClip(const std::string& name) const {
    std::string n = lower(name);
    for (size_t i = 0; i < model->clips.size(); i++)
        if (lower(model->clips[i].name) == n) return int(i);
    return -1;
}

static mat4 trs(const fmt::JointPose& p) {
    return glm::translate(mat4(1.f), p.t) * glm::mat4_cast(p.r) * glm::scale(mat4(1.f), p.s);
}

void RigInfo::build(assets::GpuModel* m) {
    model = m;
    size_t n = m->joints.size();
    order.clear();
    std::vector<char> done(n, 0);
    while (order.size() < n) {
        size_t before = order.size();
        for (size_t i = 0; i < n; i++)
            if (!done[i] && (m->joints[i].parent < 0 || done[m->joints[i].parent])) { order.push_back(int(i)); done[i] = 1; }
        if (order.size() == before) { logError("%s: cyclic skeleton", m->name.c_str()); break; }
    }
    // Name-based lookup with hierarchy fallback.
    std::vector<int> childCount(n, 0);
    for (auto& j : m->joints) if (j.parent >= 0) childCount[j.parent]++;
    for (size_t i = 0; i < n; i++) {
        std::string nm = lower(m->joints[i].name);
        if (nm.find("head") != std::string::npos && head < 0) head = int(i);
        if (nm.find("neck") != std::string::npos) neck = int(i);
        if ((nm.find("spine") != std::string::npos || nm.find("chest") != std::string::npos)) spineEnd = int(i);
    }
    // Bind-pose globals.
    std::vector<mat4> g(n);
    for (int i : order) {
        mat4 l = trs(m->bindPose[i]);
        g[i] = m->joints[i].parent >= 0 ? g[m->joints[i].parent] * l : m->skeletonRoot * l;
    }
    if (head >= 0) {
        headBind = vec3(g[head][3]);
        vec3 root = vec3(g[order[0]][3]);
        vec3 f = headBind - root;
        f.y = 0;
        if (glm::length(f) > 1e-3f) modelYawOffset = -std::atan2(f.x, f.z);
    }
    // Feet: leaf joints close to the lowest point.
    float minY = 1e9f;
    for (size_t i = 0; i < n; i++) minY = std::min(minY, g[i][3].y);
    feet.clear();
    for (size_t i = 0; i < n; i++)
        if (childCount[i] == 0 && g[i][3].y < minY + .12f * (m->boundsMax.y - m->boundsMin.y)) feet.push_back(int(i));
    // A rig with named foot pads ("pad_fore.L", "pad_hind.R"; the elephant) is measured on those alone: its other leaf joints near the ground
    // (trunk-tip joints, for one) swing about and would spoil the stance-foot speed.
    {
        std::vector<int> pads;
        for (int f : feet) if (lower(m->joints[f].name).find("pad_") != std::string::npos) pads.push_back(f);
        if (pads.size() >= 2) feet = pads;
    }
    groundOffset = -m->boundsMin.y;


    // Stance-foot speed per clip: how fast feet travel backwards while near the ground.
    clipGroundSpeed.assign(m->clips.size(), 0.f);
    for (size_t c = 0; c < m->clips.size(); c++) {
        auto& clip = m->clips[c];
        if (feet.empty() || clip.frameCount < 3) continue;
        std::vector<mat4> gc(n);
        std::vector<std::vector<vec3>> track(feet.size());
        for (uint32_t f = 0; f < clip.frameCount; f++) {
            for (int i : order) {
                mat4 l = trs(clip.frames[size_t(f) * n + i]);
                gc[i] = m->joints[i].parent >= 0 ? gc[m->joints[i].parent] * l : m->skeletonRoot * l;
            }
            for (size_t k = 0; k < feet.size(); k++) track[k].push_back(vec3(gc[feet[k]][3]));
        }
        std::vector<float> speeds;
        for (auto& t : track) {
            float lo = 1e9f, hi = -1e9f;
            for (auto& p : t) { lo = std::min(lo, p.y); hi = std::max(hi, p.y); }
            float thresh = lo + (hi - lo) * .3f;
            for (size_t f = 1; f < t.size(); f++) {
                if (t[f].y > thresh || t[f - 1].y > thresh) continue;
                vec3 d = t[f] - t[f - 1];
                d.y = 0;
                speeds.push_back(glm::length(d) * clip.fps);
            }
        }
        if (speeds.size() > 4) {
            std::nth_element(speeds.begin(), speeds.begin() + speeds.size() / 2, speeds.end());
            clipGroundSpeed[c] = speeds[speeds.size() / 2];
        }
    }
}

void AnimPlayer::play(int clip, float fade, float rate, bool loop, float start) {
    if (clip < 0) return;
    if (clip == clipA) {
        rateA = rate;
        loopA = loop;
        return;
    }
    clipB = clipA; timeB = timeA; rateB = rateA;
    clipA = clip; timeA = start; rateA = rate; loopA = loop;
    blend = clipB >= 0 ? 0.f : 1.f;
    fadeRate = 1.f / std::max(fade, .01f);
}

void AnimPlayer::advance(const RigInfo& rig, float dt) {
    auto& clips = rig.model->clips;
    if (clipA >= 0) {
        timeA += dt * rateA;
        float d = clips[clipA].duration;
        if (loopA) timeA = std::fmod(timeA, d);
        else timeA = std::min(timeA, d);
    }
    if (clipB >= 0) {
        timeB += dt * rateB;
        timeB = std::fmod(timeB, clips[clipB].duration);
    }
    blend = std::min(1.f, blend + dt * fadeRate);
    if (blend >= 1.f) clipB = -1;
}

static void sampleClip(const fmt::Clip& c, size_t joints, float t, std::vector<fmt::JointPose>& out) {
    float fr = std::fmod(std::max(t, 0.f), c.duration) * c.fps;
    uint32_t f0 = std::min(uint32_t(fr), c.frameCount - 1), f1 = (f0 + 1 >= c.frameCount) ? 0 : f0 + 1;
    float a = fr - float(f0);
    const fmt::JointPose* p0 = &c.frames[size_t(f0) * joints];
    const fmt::JointPose* p1 = &c.frames[size_t(f1) * joints];
    out.resize(joints);
    for (size_t j = 0; j < joints; j++) {
        out[j].t = glm::mix(p0[j].t, p1[j].t, a);
        out[j].r = glm::normalize(glm::slerp(p0[j].r, p1[j].r, a));
        out[j].s = glm::mix(p0[j].s, p1[j].s, a);
    }
}

void evaluatePose(const RigInfo& rig, const AnimPlayer& a, float extra, const mat4& world, const vec3& lookDirWorld, float lookWeight,
                  std::vector<mat4>& palette, int offset, PoseOut* out) {
    auto* m = rig.model;
    size_t n = m->joints.size();
    static thread_local std::vector<fmt::JointPose> poseA, poseB;
    static thread_local std::vector<mat4> g;
    if (a.clipA < 0) return;
    sampleClip(m->clips[a.clipA], n, a.timeA + extra * a.rateA, poseA);
    if (a.clipB >= 0 && a.blend < 1.f) {
        sampleClip(m->clips[a.clipB], n, a.timeB + extra * a.rateB, poseB);
        float w = a.blend + extra * a.fadeRate;
        w = std::clamp(w, 0.f, 1.f);
        w = w * w * (3 - 2 * w);
        for (size_t j = 0; j < n; j++) {
            poseA[j].t = glm::mix(poseB[j].t, poseA[j].t, w);
            poseA[j].r = glm::normalize(glm::slerp(poseB[j].r, poseA[j].r, w));
            poseA[j].s = glm::mix(poseB[j].s, poseA[j].s, w);
        }
    }
    g.resize(n);
    // Inverse world rotation brings the look target into model space.
    glm::mat3 invRot = glm::transpose(glm::mat3(world));
    for (int i : rig.order) {
        mat4 l = trs(poseA[i]);
        mat4 parent = m->joints[i].parent >= 0 ? g[m->joints[i].parent] : m->skeletonRoot;
        // Procedural look: rotate neck (40%) and head (60%) in model space toward the stimulus, clamped.
        if (lookWeight > .001f && (i == rig.head || i == rig.neck)) {
            mat4 pose = parent * l;
            vec3 pos(pose[3]);
            vec3 fwdM = glm::normalize(rig.headBind - vec3(m->skeletonRoot[3]));
            fwdM.y = 0;
            fwdM = glm::length(fwdM) > 1e-3f ? glm::normalize(fwdM) : vec3(0, 0, 1);
            vec3 target = glm::normalize(invRot * lookDirWorld);
            float dot = glm::clamp(glm::dot(fwdM, target), -1.f, 1.f);
            float angle = std::acos(dot);
            const float maxAngle = glm::radians(70.f);
            if (angle > 1e-3f) {
                vec3 axis = glm::cross(fwdM, target);
                if (glm::length(axis) > 1e-4f) {
                    axis = glm::normalize(axis);
                    float share = (i == rig.head ? .6f : .4f) * lookWeight;
                    quat q = glm::angleAxis(std::min(angle, maxAngle) * share, axis);
                    glm::mat3 R = glm::mat3_cast(q) * glm::mat3(pose);
                    g[i] = mat4(R);
                    g[i][3] = glm::vec4(pos, 1.f);
                    continue;
                }
            }
        }
        g[i] = parent * l;
    }
    if (int(palette.size()) < offset + int(n)) palette.resize(offset + n);
    for (size_t i = 0; i < n; i++) palette[offset + i] = g[i] * m->joints[i].inverseBind;
    if (out && rig.head >= 0) {
        out->headPos = vec3(world * g[rig.head][3]);
        out->headForward = glm::normalize(glm::mat3(world) * (rig.neck >= 0 ? vec3(g[rig.head][3]) - vec3(g[rig.neck][3]) : vec3(0, 0, 1)));
    }
}

}  // namespace wl::wildlife
