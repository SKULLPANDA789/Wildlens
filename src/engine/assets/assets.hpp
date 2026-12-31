// Runtime asset cache: textures and models are uploaded once, shared by name.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "engine/assets/format.hpp"
#include "rendering/gl.hpp"

namespace wl::assets {

struct GpuMaterial {
    GLuint base = 0, normal = 0, orm = 0;
    glm::vec4 baseFactor{1.f};
    float rough = 1.f, metal = 0.f;
    uint32_t flags = 0;
};

struct GpuModel {
    std::string name;
    gl::VertexArray vao;
    gl::Buffer vbo, ebo;
    std::vector<fmt::Lod> lods;
    std::vector<GpuMaterial> materials;
    glm::vec3 boundsMin{0}, boundsMax{0};
    glm::vec3 center() const { return (boundsMin + boundsMax) * .5f; }
    float radius() const { return glm::length(boundsMax - boundsMin) * .5f; }
    size_t triCount(int lod) const {
        size_t t = 0;
        for (auto& s : lods[std::min<size_t>(lod, lods.size() - 1)].subs) t += s.indexCount / 3;
        return t;
    }
    // CPU copy retained for skeleton sampling (empty for static meshes).
    std::vector<fmt::Joint> joints;
    std::vector<fmt::JointPose> bindPose;
    std::vector<fmt::Clip> clips;
    glm::mat4 skeletonRoot{1.f};
};

class AssetCache {
public:
    explicit AssetCache(std::string dataRoot) : root_(std::move(dataRoot)) {}
    GLuint texture(const std::string& stem);  // 0 + logged error on failure (never substitutes another asset)
    GpuModel* model(const std::string& name);
    // Loads several same-sized cooked textures into one array, in order.
    bool textureArray(const std::vector<std::string>& stems, gl::Texture& out);
    std::vector<std::string> errors;
    const std::string& root() const { return root_; }
    size_t modelBytes = 0;
private:
    std::string root_;
    std::map<std::string, gl::Texture> textures_;
    std::map<std::string, std::unique_ptr<GpuModel>> models_;
};

}  // namespace wl::assets
