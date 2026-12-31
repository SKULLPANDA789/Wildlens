// Navigation drawing: minimap, full-screen map, compass marker and tracker readout (Sprint 2, S2-04).
// Everything here draws from Game::nav (the tracked animal's live position) and the live animal list through world::MapView,
// so a marker is always where the animal is. The projection and bearing maths are unit-tested in world/mapview.cpp.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "engine/game.hpp"

namespace wl::game {

using glm::vec2;

namespace {

const ImU32 cInk = IM_COL32(236, 231, 217, 255), cDim = IM_COL32(190, 184, 165, 215), cAccent = IM_COL32(232, 164, 72, 255), cOk = IM_COL32(110, 225, 130, 255);

ImVec2 iv(vec2 v) { return ImVec2(v.x, v.y); }
vec2 gv(ImVec2 v) { return {v.x, v.y}; }

void shadowText(ImDrawList* d, float size, ImVec2 p, ImU32 col, const char* s) {
    ImFont* f = ImGui::GetFont();
    d->AddText(f, size, ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 210), s);
    d->AddText(f, size, p, col, s);
}
float textWidth(float size, const char* s) { return ImGui::GetFont()->CalcTextSizeA(size, 1e6f, 0.f, s).x; }

ImU32 rgbCol(uint32_t c) { return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255); }

// A species marker: a shape for the kind of animal (disc for mammals, diamond for birds, square for the introduced safari wildlife),
// the species' own bright colour inside a dark ring, and its letter, so animals can be told apart on the map and not only seen.
// `r` is the radius of the shape in pixels; the letter is drawn when it is large enough to read.
void drawSpeciesMarker(ImDrawList* d, vec2 c, float r, const SpeciesMark& m) {
    const ImU32 fill = rgbCol(m.rgb), ring = IM_COL32(8, 8, 6, 245);
    switch (m.shape) {
        case MarkShape::Disc:
            d->AddCircleFilled(iv(c), r + 2.f, ring);
            d->AddCircleFilled(iv(c), r, fill);
            break;
        case MarkShape::Diamond: {
            const float R = r * 1.3f;
            ImVec2 o[4] = {ImVec2(c.x, c.y - R - 2.f), ImVec2(c.x + R + 2.f, c.y), ImVec2(c.x, c.y + R + 2.f), ImVec2(c.x - R - 2.f, c.y)};
            ImVec2 i[4] = {ImVec2(c.x, c.y - R), ImVec2(c.x + R, c.y), ImVec2(c.x, c.y + R), ImVec2(c.x - R, c.y)};
            d->AddConvexPolyFilled(o, 4, ring);
            d->AddConvexPolyFilled(i, 4, fill);
            break;
        }
        case MarkShape::Square:
            d->AddRectFilled(ImVec2(c.x - r - 2.f, c.y - r - 2.f), ImVec2(c.x + r + 2.f, c.y + r + 2.f), ring, 3.f);
            d->AddRectFilled(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), fill, 2.f);
            break;
    }
    if (r >= 5.5f) {
        const float fs = std::max(10.f, r * 1.45f);
        const char s[2] = {m.letter, 0};
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, 1e6f, 0.f, s);
        d->AddText(ImGui::GetFont(), fs, ImVec2(c.x - ts.x * .5f, c.y - ts.y * .5f), rgbCol(m.textRgb), s);
    }
}

ImTextureID mapTextureId(Game& g) { return (ImTextureID)(intptr_t)g.mapTex.id; }

void drawDiamond(ImDrawList* d, vec2 c, float r, ImU32 fill, ImU32 edge) {
    ImVec2 p[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y)};
    d->AddConvexPolyFilled(p, 4, fill);
    d->AddPolyline(p, 4, edge, ImDrawFlags_Closed, 1.2f);
}

// The player: a view cone and an arrow pointing the way they face (on any map rotation).
void drawPlayer(ImDrawList* d, Game& g, const world::MapView& mv, float scale, float coneRadius) {
    vec2 here = g.playerXZ(), fwd(std::sin(g.yaw), std::cos(g.yaw));
    vec2 p = mv.toScreen(here);
    vec2 dir = mv.toScreen(here + fwd * 10.f) - p;
    float l = glm::length(dir);
    dir = l > 1e-4f ? dir / l : vec2(0.f, -1.f);
    float half = std::atan(std::tan(glm::radians(30.f)) * (float(g.fb.x) / float(std::max(g.fb.y, 1)))), ang = std::atan2(dir.y, dir.x);
    if (coneRadius > 0.f) {
        ImVec2 poly[10];
        int n = 0;
        poly[n++] = iv(p);
        for (int i = 0; i <= 8; i++) {
            float a = ang - half + 2.f * half * float(i) / 8.f;
            poly[n++] = ImVec2(p.x + std::cos(a) * coneRadius, p.y + std::sin(a) * coneRadius);
        }
        d->AddConvexPolyFilled(poly, n, IM_COL32(255, 255, 255, 38));
        d->AddLine(iv(p), poly[1], IM_COL32(255, 255, 255, 90), 1.f);
        d->AddLine(iv(p), poly[9], IM_COL32(255, 255, 255, 90), 1.f);
    }
    vec2 perp(-dir.y, dir.x);
    ImVec2 tip = iv(p + dir * (9.f * scale)), a = iv(p - dir * (5.f * scale) + perp * (6.f * scale)), b = iv(p - dir * (5.f * scale) - perp * (6.f * scale));
    d->AddTriangleFilled(tip, a, b, IM_COL32(255, 255, 255, 255));
    d->AddTriangle(tip, a, b, IM_COL32(20, 20, 18, 255), 1.5f);
}

void drawAnimalDot(ImDrawList* d, const wildlife::Animal& a, vec2 sp, float r) { drawSpeciesMarker(d, sp, r, speciesMark(a.sp->id)); }

// A pulsing ring around the tracked animal.
void drawTrackedRing(ImDrawList* d, vec2 sp, float baseR, double t) {
    float pulse = .5f + .5f * std::sin(float(t) * 5.f);
    d->AddCircle(iv(sp), baseR + 2.f * pulse, IM_COL32(0, 0, 0, 220), 24, 4.f);
    d->AddCircle(iv(sp), baseR + 2.f * pulse, IM_COL32(255, 255, 255, 255), 24, 2.2f);
}

}  // namespace

// --- compass -----------------------------------------------------------------------------------------------------
void drawCompassMarker(Game& g, ImDrawList* d, float cx, float y, float span) {
    if (!g.nav.valid) return;
    float da = g.nav.relativeDeg;
    char b[24];
    std::snprintf(b, sizeof b, "%s", world::distanceText(g.nav.distanceM).c_str());
    if (std::abs(da) <= 60.f) {
        float x = cx + da / 60.f * span;
        drawDiamond(d, vec2(x, y + 4.f), 6.5f, IM_COL32(255, 255, 255, 255), IM_COL32(20, 20, 18, 255));
        shadowText(d, 15.f, ImVec2(x - textWidth(15.f, b) * .5f, y + 29.f), IM_COL32(255, 255, 255, 235), b);
    } else {
        // Off the tape: an arrow on the side the target lies, pointing the way to turn.
        float s = da > 0 ? 1.f : -1.f, x = cx + s * span;
        d->AddTriangleFilled(ImVec2(x + s * 9.f, y + 4.f), ImVec2(x - s * 3.f, y - 4.f), ImVec2(x - s * 3.f, y + 12.f), IM_COL32(255, 255, 255, 255));
        shadowText(d, 15.f, ImVec2(s > 0 ? x - textWidth(15.f, b) - 8.f : x + 12.f, y + 29.f), IM_COL32(255, 255, 255, 235), b);
    }
}

void drawTrackerReadout(Game& g, ImDrawList* d, float W) {
    char b[200];
    if (g.nav.valid)
        std::snprintf(b, sizeof b, "TRACKING   %s   %s   %s", g.nav.speciesName.c_str(), world::distanceText(g.nav.distanceM).c_str(), world::compassLabel(g.nav.bearingDeg));
    else
        std::snprintf(b, sizeof b, "No target. Press T to track an objective, M for the map.");
    shadowText(d, 16.f, ImVec2(W * .5f - textWidth(16.f, b) * .5f, 76.f), g.nav.valid ? IM_COL32(255, 255, 255, 235) : cDim, b);
}

// --- minimap -----------------------------------------------------------------------------------------------------
void drawMinimap(Game& g, ImDrawList* d, float W, float H) {
    // Compact (about 178 px at 1080p, it was 227): the markers are large and lettered, so the map itself can be small.
    const float S = std::clamp(H * .165f, 150.f, 200.f);
    const float range = 300.f;                                    // metres from the player to the edge of the square
    ImVec2 p0(W - S - 16.f, 58.f), p1(p0.x + S, p0.y + S);
    vec2 centre((p0.x + p1.x) * .5f, (p0.y + p1.y) * .5f);
    world::MapView mv;
    mv.centreWorld = g.playerXZ();
    mv.centreScreen = centre;
    mv.metresPerPixel = 2.f * range / S;
    mv.rotation = g.minimapNorthUp ? 0.f : world::headingRotation(g.yaw);
    auto inside = [&](vec2 s, float m) { return s.x > p0.x + m && s.x < p1.x - m && s.y > p0.y + m && s.y < p1.y - m; };

    d->AddRectFilled(ImVec2(p0.x - 3, p0.y - 3), ImVec2(p1.x + 3, p1.y + 3), IM_COL32(8, 10, 8, 170), 8.f);
    d->PushClipRect(p0, p1, true);
    d->AddRectFilled(p0, p1, IM_COL32(14, 16, 14, 255));
    // The reserve, drawn as a rotated quad; beyond its edge is empty.
    vec2 mn = world::Reserve::min(), mx = world::Reserve::max();
    vec2 tl = mv.toScreen(mn), tr = mv.toScreen({mx.x, mn.y}), br = mv.toScreen(mx), bl = mv.toScreen({mn.x, mx.y});
    d->AddImageQuad(mapTextureId(g), iv(tl), iv(tr), iv(br), iv(bl), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), IM_COL32(255, 255, 255, 240));
    d->AddQuad(iv(tl), iv(tr), iv(br), iv(bl), IM_COL32(232, 164, 72, 255), 2.5f);   // the reserve boundary

    for (auto& poi : world::pointsOfInterest()) {
        vec2 s = mv.toScreen({poi.x, poi.z});
        if (inside(s, 10.f)) drawDiamond(d, s, 4.f, IM_COL32(20, 20, 18, 235), IM_COL32(236, 231, 217, 255));
    }
    const wildlife::Animal* tracked = g.nav.valid ? g.wild.byId(g.nav.animalId) : nullptr;
    // Animals nearer to the player are drawn later, so a close animal is never hidden under a distant one of a herd.
    std::vector<const wildlife::Animal*> shown;
    for (auto& a : g.wild.animals())
        if (&a != tracked && inside(mv.toScreen(a.pos), 8.f)) shown.push_back(&a);
    std::sort(shown.begin(), shown.end(), [&](const wildlife::Animal* x, const wildlife::Animal* y) { return x->distToPlayer > y->distToPlayer; });
    for (const wildlife::Animal* a : shown) drawAnimalDot(d, *a, mv.toScreen(a->pos), 6.6f);
    drawPlayer(d, g, mv, 1.f, S * .42f);
    if (tracked) {
        vec2 s = mv.toScreen(g.nav.world);
        if (inside(s, 12.f)) {
            drawTrackedRing(d, s, 12.f, g.simSeconds());
            drawAnimalDot(d, *tracked, s, 7.6f);
        } else {
            // Out of range: an arrow on the rim pointing at it.
            vec2 dir = s - centre;
            float l = glm::length(dir);
            dir = l > 1e-3f ? dir / l : vec2(0.f, -1.f);
            float t = std::min((S * .5f - 13.f) / std::max(std::abs(dir.x), 1e-3f), (S * .5f - 13.f) / std::max(std::abs(dir.y), 1e-3f));
            vec2 e = centre + dir * t, perp(-dir.y, dir.x);
            d->AddTriangleFilled(iv(e + dir * 10.f), iv(e - dir * 4.f + perp * 8.f), iv(e - dir * 4.f - perp * 8.f), IM_COL32(255, 255, 255, 255));
            d->AddTriangle(iv(e + dir * 10.f), iv(e - dir * 4.f + perp * 8.f), iv(e - dir * 4.f - perp * 8.f), IM_COL32(20, 20, 18, 255), 1.5f);
        }
    }
    // Scale bar: 100 m.
    float barPx = 100.f / mv.metresPerPixel;
    d->AddLine(ImVec2(p0.x + 10.f, p1.y - 12.f), ImVec2(p0.x + 10.f + barPx, p1.y - 12.f), IM_COL32(0, 0, 0, 230), 4.f);
    d->AddLine(ImVec2(p0.x + 10.f, p1.y - 12.f), ImVec2(p0.x + 10.f + barPx, p1.y - 12.f), IM_COL32(255, 255, 255, 255), 2.f);
    shadowText(d, 13.f, ImVec2(p0.x + 14.f + barPx, p1.y - 21.f), IM_COL32(255, 255, 255, 230), "100 m");
    d->PopClipRect();
    d->AddRect(p0, p1, IM_COL32(236, 231, 217, 150), 6.f, 0, 1.6f);
    // North marker on the rim, wherever north is.
    vec2 north = mv.toScreen(g.playerXZ() + vec2(0.f, -100.f)) - centre;
    float nl = glm::length(north);
    north = nl > 1e-3f ? north / nl : vec2(0.f, -1.f);
    vec2 np = centre + north * (S * .5f - 11.f);
    d->AddCircleFilled(iv(np), 9.f, IM_COL32(8, 10, 8, 235));
    d->AddCircle(iv(np), 9.f, cAccent, 16, 1.4f);
    shadowText(d, 14.f, ImVec2(np.x - textWidth(14.f, "N") * .5f, np.y - 8.f), cAccent, "N");
    // Caption, then the nearby wildlife: what is around, how far and which way, nearest first. Each row carries the same marker as
    // the map, so a glance at the list tells which dot is which. The list comes from game/nearby.cpp (unit-tested).
    char b[160];
    std::snprintf(b, sizeof b, "NEARBY WILDLIFE   (N: %s)", g.minimapNorthUp ? "north-up" : "heading-up");
    shadowText(d, 13.f, ImVec2(p1.x - textWidth(13.f, b), p1.y + 6.f), cDim, b);
    float y = p1.y + 26.f;
    const float lx = std::min(p0.x, p1.x - 236.f);   // the rows are wider than the small map: they extend to its left
    const auto& list = g.nearbyList();
    const std::string trackedSpecies = g.nav.valid ? g.nav.speciesId : std::string();
    if (list.empty()) {
        shadowText(d, 14.f, ImVec2(lx, y), cDim, "Nothing within 400 m.");
        shadowText(d, 14.f, ImVec2(lx, y + 18.f), cDim, "G finds the nearest animal.");
    }
    for (const NearbyEntry& e : list) {
        const std::string row = nearbyRowText(e);
        const float rowH = 22.f;
        const bool isTracked = e.speciesId == trackedSpecies || (g.nav.valid && std::string(speciesMark(e.speciesId).group) == speciesMark(trackedSpecies).group);
        d->AddRectFilled(ImVec2(lx - 4.f, y - 2.f), ImVec2(p1.x + 3.f, y + rowH - 3.f), isTracked ? IM_COL32(232, 164, 72, 80) : IM_COL32(8, 10, 8, 150), 4.f);
        drawSpeciesMarker(d, vec2(lx + 9.f, y + 8.f), 6.f, speciesMark(e.speciesId));
        shadowText(d, 15.f, ImVec2(lx + 24.f, y), isTracked ? IM_COL32(255, 255, 255, 255) : cInk, row.c_str());
        y += rowH;
    }
}

// --- full map ----------------------------------------------------------------------------------------------------
void drawFullMap(Game& g, ImDrawList* d, float W, float H) {
    ImGuiIO& io = ImGui::GetIO();
    d->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(5, 7, 5, 200));
    const float side = std::min(H - 120.f, W * .62f);
    ImVec2 m0(54.f, (H - side) * .5f + 10.f), m1(m0.x + side, m0.y + side);
    world::MapView mv;
    mv.centreWorld = world::Reserve::centre();
    mv.centreScreen = vec2((m0.x + m1.x) * .5f, (m0.y + m1.y) * .5f);
    mv.metresPerPixel = world::Reserve::width() / side;
    mv.rotation = 0.f;

    d->AddRectFilled(ImVec2(m0.x - 4, m0.y - 4), ImVec2(m1.x + 4, m1.y + 4), IM_COL32(236, 231, 217, 60), 4.f);
    d->AddImage(mapTextureId(g), m0, m1, ImVec2(0, 0), ImVec2(1, 1));
    // 500 m grid with labels in metres from the reserve's north-west corner.
    for (int k = 1; k < 4; k++) {
        float o = side * float(k) / 4.f;
        d->AddLine(ImVec2(m0.x + o, m0.y), ImVec2(m0.x + o, m1.y), IM_COL32(255, 255, 255, 38), 1.f);
        d->AddLine(ImVec2(m0.x, m0.y + o), ImVec2(m1.x, m0.y + o), IM_COL32(255, 255, 255, 38), 1.f);
    }
    for (int k = 0; k <= 4; k++) {
        char b[16];
        std::snprintf(b, sizeof b, "%d", k * 500);
        float o = side * float(k) / 4.f;
        shadowText(d, 13.f, ImVec2(m0.x + o - textWidth(13.f, b) * .5f, m0.y - 20.f), cDim, b);
        if (k > 0 && k < 4) shadowText(d, 13.f, ImVec2(m0.x - 8.f - textWidth(13.f, b), m0.y + o - 8.f), cDim, b);
    }
    d->AddRect(m0, m1, cAccent, 0.f, 0, 3.f);   // the reserve boundary

    vec2 mp = gv(io.MousePos);
    bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const wildlife::Animal* hover = nullptr;
    float hoverD = 14.f;
    const wildlife::Animal* tracked = g.nav.valid ? g.wild.byId(g.nav.animalId) : nullptr;

    {
        // Place names: where two labels would overlap (the elephant clearing and the loch shore are 60 m apart), the later one moves down a line.
        std::vector<std::pair<ImVec2, ImVec2>> placed;
        for (auto& poi : world::pointsOfInterest()) {
            vec2 s = mv.toScreen({poi.x, poi.z});
            drawDiamond(d, s, 5.f, IM_COL32(20, 20, 18, 235), IM_COL32(236, 231, 217, 255));
            const float w = textWidth(14.f, poi.label);
            ImVec2 a(s.x + 9.f, s.y - 8.f);
            for (int tries = 0; tries < 6; tries++) {
                bool clash = false;
                for (const auto& r : placed) clash |= a.x < r.second.x && a.x + w > r.first.x && a.y < r.second.y && a.y + 16.f > r.first.y;
                if (!clash) break;
                a.y += 16.f;
            }
            placed.push_back({a, ImVec2(a.x + w, a.y + 16.f)});
            shadowText(d, 14.f, a, IM_COL32(236, 231, 217, 230), poi.label);
        }
    }
    if (tracked) {   // a line from the player to the tracked animal, with the distance on it
        vec2 a = mv.toScreen(g.playerXZ()), b = mv.toScreen(g.nav.world);
        d->AddLine(iv(a), iv(b), IM_COL32(0, 0, 0, 200), 4.f);
        d->AddLine(iv(a), iv(b), IM_COL32(255, 255, 255, 190), 1.6f);
        std::string t = world::distanceText(g.nav.distanceM);
        vec2 mid = (a + b) * .5f;
        shadowText(d, 15.f, ImVec2(mid.x + 6.f, mid.y - 18.f), IM_COL32(255, 255, 255, 240), t.c_str());
    }
    for (auto& a : g.wild.animals()) {
        vec2 s = mv.toScreen(a.pos);
        if (&a != tracked) drawAnimalDot(d, a, s, 8.f);
        float dd = glm::distance(mp, s);
        if (dd < hoverD) { hoverD = dd; hover = &a; }
    }
    if (tracked) {
        vec2 s = mv.toScreen(g.nav.world);
        drawTrackedRing(d, s, 14.f, g.simSeconds());
        drawAnimalDot(d, *tracked, s, 9.5f);
    }
    drawPlayer(d, g, mv, 1.5f, side * .12f);
    // Scale bar and north arrow.
    float barPx = 200.f / mv.metresPerPixel;
    d->AddLine(ImVec2(m0.x + 16.f, m1.y - 18.f), ImVec2(m0.x + 16.f + barPx, m1.y - 18.f), IM_COL32(0, 0, 0, 230), 5.f);
    d->AddLine(ImVec2(m0.x + 16.f, m1.y - 18.f), ImVec2(m0.x + 16.f + barPx, m1.y - 18.f), IM_COL32(255, 255, 255, 255), 2.5f);
    shadowText(d, 14.f, ImVec2(m0.x + 22.f + barPx, m1.y - 28.f), IM_COL32(255, 255, 255, 240), "200 m");
    d->AddTriangleFilled(ImVec2(m1.x - 28.f, m0.y + 14.f), ImVec2(m1.x - 40.f, m0.y + 46.f), ImVec2(m1.x - 16.f, m0.y + 46.f), IM_COL32(236, 231, 217, 230));
    shadowText(d, 16.f, ImVec2(m1.x - 34.f, m0.y + 48.f), cAccent, "N");

    // Hover card and click: pick an animal to track.
    if (hover) {
        char b[160];
        float dist = world::horizontalDistance(g.playerXZ(), hover->pos);
        std::snprintf(b, sizeof b, "%s, %s, %s %s", hover->sp->name.c_str(), wildlife::behaviourLabel(hover->behaviour), world::distanceText(dist).c_str(), world::compassLabel(world::bearingDeg(g.playerXZ(), hover->pos)));
        float w = textWidth(15.f, b) + 20.f;
        ImVec2 q(std::min(mp.x + 16.f, W - w - 8.f), mp.y + 16.f);
        d->AddRectFilled(q, ImVec2(q.x + w, q.y + 26.f), IM_COL32(8, 10, 8, 240), 4.f);
        d->AddText(ImGui::GetFont(), 15.f, ImVec2(q.x + 10.f, q.y + 4.f), cInk, b);
        if (clicked) g.trackAnimal(hover->id);
    }

    // Side panel: title, objectives (click to track), tracked target, legend, keys.
    float x = m1.x + 34.f, y = m0.y - 4.f;
    shadowText(d, 26.f, ImVec2(x, y), cInk, "RESERVE MAP");
    y += 34.f;
    char sz[64];
    std::snprintf(sz, sizeof sz, "%.1f x %.1f km  |  contours every 20 m", world::Reserve::width() / 1000.f, world::Reserve::depth() / 1000.f);
    shadowText(d, 15.f, ImVec2(x, y), cDim, sz);
    y += 32.f;
    shadowText(d, 15.f, ImVec2(x, y), cDim, "OBJECTIVES  (click to track)");
    y += 24.f;
    for (size_t i = 0; i < g.objectives.size(); i++) {
        auto& o = g.objectives[i];
        const wildlife::Animal* a = g.wild.nearest(g.playerPos(), o.speciesId);
        char b[220];
        std::snprintf(b, sizeof b, "%s %s", o.done ? "[x]" : "[ ]", o.title.c_str());
        bool isTracked = g.trackedObjective == int(i);
        ImVec2 r0(x - 6.f, y - 2.f), r1(W - 30.f, y + 22.f);
        bool over = mp.x >= r0.x && mp.x <= r1.x && mp.y >= r0.y && mp.y <= r1.y;
        if (isTracked || over) d->AddRectFilled(r0, r1, isTracked ? IM_COL32(232, 164, 72, 70) : IM_COL32(255, 255, 255, 25), 3.f);
        shadowText(d, 16.f, ImVec2(x, y), o.done ? cOk : cInk, b);
        if (a && !o.done) {
            char db[40];
            std::snprintf(db, sizeof db, "%s", world::distanceText(world::horizontalDistance(g.playerXZ(), a->pos)).c_str());
            shadowText(d, 15.f, ImVec2(W - 36.f - textWidth(15.f, db), y), cDim, db);
        }
        if (over && clicked) g.trackObjective(int(i));
        y += 26.f;
    }
    y += 16.f;
    shadowText(d, 15.f, ImVec2(x, y), cDim, "LEGEND");
    y += 24.f;
    // One entry per kind of animal (the three red deer share one), each with its own marker: shape = mammal / bird / safari wildlife.
    {
        std::vector<const SpeciesMark*> kinds;
        for (const SpeciesMark& m : allSpeciesMarks()) {
            bool dup = false;
            for (const SpeciesMark* k : kinds) dup |= std::string(k->group) == m.group;
            if (!dup) kinds.push_back(&m);
        }
        for (size_t k = 0; k < kinds.size(); k++) {
            float cx = x + 10.f + float(k % 3) * 150.f, cy = y + 9.f + float(k / 3) * 26.f;
            drawSpeciesMarker(d, vec2(cx, cy), 8.f, *kinds[k]);
            shadowText(d, 15.f, ImVec2(cx + 17.f, cy - 9.f), cInk, kinds[k]->group);
        }
        y += 26.f * float((kinds.size() + 2) / 3) + 10.f;
    }
    d->AddTriangleFilled(ImVec2(x + 8.f, y), ImVec2(x + 2.f, y + 14.f), ImVec2(x + 14.f, y + 14.f), IM_COL32(255, 255, 255, 255));
    shadowText(d, 15.f, ImVec2(x + 26.f, y - 3.f), cInk, "You, with your view cone");
    y += 26.f;
    d->AddCircle(ImVec2(x + 8.f, y + 6.f), 8.f, IM_COL32(255, 255, 255, 255), 20, 2.2f);
    shadowText(d, 15.f, ImVec2(x + 26.f, y - 3.f), cInk, "Tracked animal (follows it as it moves)");
    y += 26.f;
    drawDiamond(d, vec2(x + 8.f, y + 6.f), 5.f, IM_COL32(20, 20, 18, 235), IM_COL32(236, 231, 217, 255));
    shadowText(d, 15.f, ImVec2(x + 26.f, y - 3.f), cInk, "Place");
    y += 26.f;
    d->AddRect(ImVec2(x + 1.f, y + 1.f), ImVec2(x + 15.f, y + 13.f), cAccent, 0.f, 0, 2.5f);
    shadowText(d, 15.f, ImVec2(x + 26.f, y - 3.f), cInk, "Edge of the reserve");
    y += 38.f;
    if (g.nav.valid) {
        char b[200];
        std::snprintf(b, sizeof b, "Tracking: %s", g.nav.speciesName.c_str());
        shadowText(d, 18.f, ImVec2(x, y), IM_COL32(255, 255, 255, 255), b);
        y += 26.f;
        std::snprintf(b, sizeof b, "%s to the %s, %s", world::distanceText(g.nav.distanceM).c_str(), world::compassLabel(g.nav.bearingDeg), g.wild.byId(g.nav.animalId) ? wildlife::behaviourLabel(g.wild.byId(g.nav.animalId)->behaviour) : "");
        shadowText(d, 16.f, ImVec2(x, y), cDim, b);
    } else {
        shadowText(d, 16.f, ImVec2(x, y), cDim, "Nothing tracked. Click an objective or an animal.");
    }
    shadowText(d, 15.f, ImVec2(54.f, H - 34.f), cDim, "M or Esc  close      T  next objective      G  nearest animal      N  minimap north-up / heading-up      Click an animal  track it");
}

}  // namespace wl::game
