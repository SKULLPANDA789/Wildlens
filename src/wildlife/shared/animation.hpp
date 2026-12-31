// Skeletal animation: uniform-rate clip sampling, cross-fading, procedural head-look on top of authored clips.
// In-place clips only (no root motion): gameplay moves the animal, playback rate is matched to ground speed so feet do not slide.
#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

#include "engine/assets/assets.hpp"

namespace wl::wildlife {

struct RigInfo {
    assets::GpuModel* model = nullptr;
    std::vector<int> order;                  // joints sorted parents-first
    int head = -1, neck = -1, spineEnd = -1;
    std::vector<int> feet;
    float modelYawOffset = 0.f;              // rotates the asset's nose direction to +Z
    float groundOffset = 0.f;                // lift so feet meet the ground
    glm::vec3 headBind{0};
    std::vector<float> clipGroundSpeed;      // measured stance-foot speed per clip, m/s (0 if stationary)
    int findClip(const std::string& name) const;
    void build(assets::GpuModel* m);
};

struct AnimPlayer {
    int clipA = -1, clipB = -1;
    float timeA = 0, timeB = 0;
    float rateA = 1, rateB = 1;
    float blend = 1.f;       // weight of A (A = current, B = fading out)
    float fadeRate = 4.f;
    bool loopA = true;
    void play(int clip, float fade = .28f, float rate = 1.f, bool loop = true, float startTime = 0.f);
    void advance(const RigInfo& rig, float dt);
};

// Evaluates a pose, optionally advanced by `extra` seconds (used for mid-frame and mid-exposure sampling),
// writing joint palette matrices into palette[offset...] and returning world-space joint positions if requested.
struct PoseOut {
    glm::vec3 headPos{0};
    glm::vec3 headForward{0, 0, 1};
};
void evaluatePose(const RigInfo& rig, const AnimPlayer& a, float extra, const glm::mat4& world, const glm::vec3& lookDirWorld, float lookWeight,
                  std::vector<glm::mat4>& palette, int offset, PoseOut* out);

}  // namespace wl::wildlife
