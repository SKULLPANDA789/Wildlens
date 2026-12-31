// Instanced vegetation and rocks: per-group cell lists, per-view culling/LOD selection into a streaming SSBO,
// baked tree impostors, and the procedural grass patches.
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>

#include "core/log.hpp"
#include "rendering/renderer/renderer.hpp"

namespace wl::render {

using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;
using world::InstanceData;

void Renderer::initVegetation() {
    runtimes_.clear();
    runtimes_.resize(world_->groups.size());
    const float cellSize = 96.f;
    for (size_t gi = 0; gi < world_->groups.size(); gi++) {
        auto& pg = world_->groups[gi];
        auto& rt = runtimes_[gi];
        rt.model = assets_->model(pg.model);
        if (!rt.model) continue;
        std::map<std::pair<int, int>, std::vector<const InstanceData*>> bins;
        for (auto& i : pg.instances) bins[{int(std::floor(i.posScale.x / cellSize)), int(std::floor(i.posScale.z / cellSize))}].push_back(&i);
        rt.sorted.reserve(pg.instances.size());
        float modelR = rt.model->radius();
        for (auto& [key, list] : bins) {
            GroupRuntime::Cell c;
            vec3 lo(1e9f), hi(-1e9f);
            float sMax = 0;
            c.first = int(rt.sorted.size());
            for (auto* p : list) {
                lo = glm::min(lo, vec3(p->posScale));
                hi = glm::max(hi, vec3(p->posScale));
                sMax = std::max(sMax, p->posScale.w);
                rt.sorted.push_back(*p);
            }
            c.count = int(list.size());
            c.center = (lo + hi) * .5f + vec3(0, rt.model->center().y * sMax, 0);
            c.radius = glm::length(hi - lo) * .5f + modelR * sMax;
            rt.cells.push_back(c);
        }
        if (pg.impostors) bakeImpostors(rt, pg);
    }
}

// Renders 8 azimuth views of a tree into layered albedo/normal textures (unlit).
void Renderer::bakeImpostors(GroupRuntime& g, const world::PlacedGroup& pg) {
    const int W = 384, H = 768, mips = 7;
    g.impAlbedo.create2DArray(GL_RGBA8, W, H, 8, mips);
    g.impNormal.create2DArray(GL_RGBA8, W, H, 8, mips);
    gl::Texture depth;
    depth.create2D(GL_DEPTH_COMPONENT32F, W, H);
    gl::Framebuffer fb;
    fb.create();
    fb.depth(depth);
    fb.drawBuffers({GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1});
    auto* m = g.model;
    vec3 lo = m->boundsMin, hi = m->boundsMax;
    float halfW = std::max(hi.x - lo.x, hi.z - lo.z) * .5f * 1.1f;
    float botY = lo.y, topY = hi.y * 1.02f;
    // Single identity instance for the shared mesh shader.
    InstanceData one;
    one.posScale = vec4(0, 0, 0, 1);
    one.quat = vec4(0, 0, 0, 1);
    one.extra = vec4(.5f, 0, 0, 0);
    instanceSsbo.write(0, &one, sizeof one);
    glBindFramebuffer(GL_FRAMEBUFFER, fb.id);
    glViewport(0, 0, W, H);
    glDisable(GL_CULL_FACE);
    glDepthFunc(GL_LEQUAL);
    glClearDepth(1.0);
    // Instance id 0 at offset 0, no clip plane; UBO camPos/wind are irrelevant with uWindAmount=0.
    pBake.use();
    pBake.set("uInstOffset", 0);
    pBake.set("uWindAmount", 0.f);
    glBindVertexArray(m->vao.id);
    for (int v = 0; v < 8; v++) {
        float az = float(v) / 8.f * 6.2831853f;
        vec3 fwd(std::sin(az), 0, std::cos(az));  // direction from tree toward the viewer at bake time
        vec3 right(fwd.z, 0, -fwd.x);
        mat4 view = glm::lookAtRH(fwd * 60.f, vec3(0), vec3(0, 1, 0));
        // impostor uv.x runs along `right`; our quad places +right at u=1.
        mat4 viewUse = mat4(vec4(right.x, 0, fwd.x, 0), vec4(0, 1, 0, 0), vec4(right.z, 0, fwd.z, 0), vec4(0, 0, -60.f, 1));
        (void)view;
        mat4 proj = glm::orthoRH_ZO(-halfW, halfW, botY, topY, .1f, 200.f);
        pBake.set("uLightViewProj", proj * viewUse);
        glm::mat3 bakeView(viewUse);
        glProgramUniformMatrix3fv(pBake.id, pBake.loc("uBakeView"), 1, GL_FALSE, &bakeView[0][0]);
        glNamedFramebufferTextureLayer(fb.id, GL_COLOR_ATTACHMENT0, g.impAlbedo.id, 0, v);
        glNamedFramebufferTextureLayer(fb.id, GL_COLOR_ATTACHMENT1, g.impNormal.id, 0, v);
        const float clearC[4] = {.09f, .11f, .05f, 0};
        const float clearN[4] = {.5f, .5f, 1, 0};
        glClearBufferfv(GL_COLOR, 0, clearC);
        glClearBufferfv(GL_COLOR, 1, clearN);
        glClear(GL_DEPTH_BUFFER_BIT);
        for (auto& s : m->lods[0].subs) {
            auto& mat = m->materials[s.material];
            bindMaterial(mat, pBake);
            glDrawElementsInstanced(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4), 1);
        }
    }
    glGenerateTextureMipmap(g.impAlbedo.id);
    glGenerateTextureMipmap(g.impNormal.id);
    glTextureParameteri(g.impAlbedo.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(g.impAlbedo.id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(g.impNormal.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(g.impNormal.id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(g.impAlbedo.id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(g.impAlbedo.id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glEnable(GL_CULL_FACE);
    glDepthFunc(GL_GEQUAL);
    glClearDepth(0.0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g.hasImpostor = true;
    (void)pg;
}

void Renderer::gatherView(int viewIdx, const Frustum& fr, vec3 eye, float lodScale, bool shadowOnly, int cascade) {
    auto& cmds = viewCmds_[viewIdx];
    cmds.clear();
    static thread_local std::vector<InstanceData> lod0, lod1, imp;
    for (size_t gi = 0; gi < runtimes_.size(); gi++) {
        auto& rt = runtimes_[gi];
        auto& pg = world_->groups[gi];
        if (!rt.model) continue;
        if (shadowOnly && !pg.castShadow) continue;
        // Small meshes do not reach the far cascades.
        if (shadowOnly && !pg.impostors && cascade >= 3) continue;
        lod0.clear(); lod1.clear(); imp.clear();
        float cull = pg.cullDist * std::min(lodScale, 3.f), l1 = pg.lod1Dist * lodScale;
        float impD = pg.impostorDist * lodScale;
        float modelR = rt.model->radius();
        for (auto& c : rt.cells) {
            if (!fr.sphere(c.center, c.radius)) continue;
            if (glm::distance(c.center, eye) - c.radius > cull) continue;
            for (int i = c.first; i < c.first + c.count; i++) {
                auto& inst = rt.sorted[i];
                vec3 pos(inst.posScale);
                float d = glm::distance(pos, eye);
                if (d > cull) continue;
                if (!fr.sphere(pos + vec3(0, rt.model->center().y * inst.posScale.w, 0), modelR * inst.posScale.w)) continue;
                if (rt.hasImpostor && d > impD) imp.push_back(inst);
                else if (d > l1) lod1.push_back(inst);
                else lod0.push_back(inst);
            }
        }
        auto push = [&](std::vector<InstanceData>& v, int lod) {
            if (v.empty()) return;
            if ((instanceHead_ + v.size()) * sizeof(InstanceData) > instanceSsbo.region) return;  // budget guard
            instanceSsbo.write(instanceHead_ * sizeof(InstanceData), v.data(), v.size() * sizeof(InstanceData));
            DrawCmd cmd;
            cmd.model = rt.model; cmd.lod = lod; cmd.groupIndex = int(gi);
            cmd.offset = int(instanceHead_); cmd.count = int(v.size()); cmd.wind = pg.wind;
            cmds.push_back(cmd);
            instanceHead_ += v.size();
            stats.instances += int(v.size());
            if (viewIdx == kViewMain && pg.impostors) stats.visibleTrees += int(v.size());
        };
        push(lod0, 0);
        push(lod1, 1);
        push(imp, 2);
    }
}

void Renderer::bindMaterial(const assets::GpuMaterial& m, gl::Program& p) {
    int has = (m.base ? 1 : 0) | (m.normal ? 2 : 0) | (m.orm ? 4 : 0);
    if (m.base) glBindTextureUnit(0, m.base);
    if (m.normal) glBindTextureUnit(1, m.normal);
    if (m.orm) glBindTextureUnit(2, m.orm);
    p.set("uBaseFactor", m.baseFactor);
    p.set("uRoughMetal", glm::vec2(m.rough, m.metal));
    p.set("uFlags", int(m.flags));
    p.set("uHasTex", has);
}

void Renderer::drawInstanced(int viewIdx, gl::Program& mesh, gl::Program& imp, bool shadow, bool colorPass, const mat4* lightVP, const vec3& facing) {
    (void)lightVP; (void)colorPass;
    gl::Program* cur = nullptr;
    for (auto& cmd : viewCmds_[viewIdx]) {
        if (cmd.lod == 2) {
            if (cur != &imp) { imp.use(); cur = &imp; gl::bindFullscreenVao(); }
            auto& rt = runtimes_[cmd.groupIndex];
            imp.set("uInstOffset", cmd.offset);
            imp.set("uBoundsMin", cmd.model->boundsMin);
            imp.set("uBoundsMax", cmd.model->boundsMax);
            imp.set("uFacingPos", facing);
            glBindTextureUnit(0, rt.impAlbedo.id);
            glBindTextureUnit(1, rt.impNormal.id);
            glDisable(GL_CULL_FACE);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, cmd.count);
            glEnable(GL_CULL_FACE);
            stats.drawCalls++;
            stats.triangles += cmd.count * 2;
        } else {
            if (cur != &mesh) { mesh.use(); cur = &mesh; }
            glBindVertexArray(cmd.model->vao.id);
            mesh.set("uInstOffset", cmd.offset);
            mesh.set("uWindAmount", cmd.wind);
            const auto& lod = cmd.model->lods[std::min<size_t>(cmd.lod, cmd.model->lods.size() - 1)];
            for (auto& s : lod.subs) {
                auto& mt = cmd.model->materials[s.material];
                bindMaterial(mt, mesh);
                bool twoSided = (mt.flags & fmt::kMatTwoSided) != 0 || shadow;
                if (twoSided) glDisable(GL_CULL_FACE);
                glDrawElementsInstanced(GL_TRIANGLES, s.indexCount, GL_UNSIGNED_INT, (void*)(uintptr_t(s.firstIndex) * 4), cmd.count);
                if (twoSided) glEnable(GL_CULL_FACE);
                stats.drawCalls++;
                stats.triangles += (long long)(s.indexCount / 3) * cmd.count;
            }
        }
    }
    if (shadow) glDisable(GL_CULL_FACE);
}

void Renderer::drawGrass(const Camera& cam, gl::Program& prog, int quality, bool reflectionPass) {
    if (reflectionPass) return;
    prog.use();
    glDisable(GL_CULL_FACE);
    gl::bindFullscreenVao();
    prog.set("uWorldToUv", worldToUv_);
    prog.set("uClearRadius", grassClear_);
    glBindTextureUnit(4, heightTex.id);
    glBindTextureUnit(5, maskTex.id);
    mat4 vp = cam.proj * cam.view;
    Frustum fr = Frustum::fromViewProj(vp);
    struct Ring { float patchSize, nearD, farD; int tufts, blades, segs; float width; };
    float k = quality >= 2 ? 1.f : quality == 1 ? .7f : (extraLow_ ? .12f : .22f);
    // Telephoto views look at far ground magnified: push all rings out along with the zoom factor. The lower presets also
    // draw the rings over shorter distances.
    float zoom = std::clamp(glm::radians(50.f) / cam.fovY, 1.f, 8.f) * (quality >= 2 ? 1.f : quality == 1 ? .85f : (extraLow_ ? .45f : .6f));
    const Ring rings[3] = {
        {8.f, 0.f, 30.f * std::sqrt(zoom), int(1250 * k), 9, 3, 1.f},
        {14.f, 26.f * std::sqrt(zoom), 80.f * zoom * .9f, int(1250 * k), 6, 2, 1.7f},
        {20.f, 72.f * zoom * .9f, 210.f * zoom * .9f, int(760 * k), 4, 1, 3.f},
    };
    static std::vector<vec2> patches;
    for (int r = 0; r < 3; r++) {
        const Ring& R = rings[r];
        patches.clear();
        // With a long lens this ring is centred on the camera but mostly culled by the frustum.
        float maxR = R.farD + R.patchSize;
        int span = int(maxR / R.patchSize) + 1;
        vec2 c(std::floor(cam.pos.x / R.patchSize), std::floor(cam.pos.z / R.patchSize));
        for (int z = -span; z <= span; z++)
            for (int x = -span; x <= span; x++) {
                vec2 o = (c + vec2(x, z)) * R.patchSize;
                vec2 mid = o + R.patchSize * .5f;
                float d = glm::distance(mid, vec2(cam.pos.x, cam.pos.z));
                float pr = R.patchSize * .75f;
                if (d - pr > R.farD || d + pr < R.nearD) continue;
                if (!world::Reserve::contains(mid)) continue;   // no vegetation outside the playable reserve
                float h = world_->terrain.heightAt(mid.x, mid.y);
                if (!fr.sphere(vec3(mid.x, h + .5f, mid.y), pr + 1.5f)) continue;
                if (h < -1.f) continue;
                patches.push_back(o);
            }
        if (patches.empty()) continue;
        if ((patchHead_ + patches.size()) * sizeof(vec2) > patchSsbo.region) continue;
        patchSsbo.bindSub(patchHead_ * sizeof(vec2), patches.size() * sizeof(vec2));
        patchSsbo.write(patchHead_ * sizeof(vec2), patches.data(), patches.size() * sizeof(vec2));
        patchHead_ += patches.size() + 256 / sizeof(vec2);  // keep SSBO range alignment simple
        patchHead_ = (patchHead_ + 31) & ~size_t(31);
        prog.set("uTuftsPerPatch", R.tufts);
        prog.set("uBladesPerTuft", R.blades);
        prog.set("uSegments", R.segs);
        prog.set("uPatchSize", R.patchSize);
        prog.set("uWidthScale", R.width);
        prog.set("uFadeRange", vec2(R.farD * .82f, R.farD));
        glDrawArraysInstanced(GL_TRIANGLES, 0, R.segs * 6 * R.blades, R.tufts * int(patches.size()));
        stats.drawCalls++;
        stats.grassPatches += int(patches.size());
        stats.triangles += (long long)(R.tufts) * patches.size() * R.blades * R.segs * 2;
    }
    glEnable(GL_CULL_FACE);
}

}  // namespace wl::render
