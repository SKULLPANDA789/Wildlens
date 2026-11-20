#include "wildlife/wildlife.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.hpp"

namespace wl::wildlife {

using glm::mat4; using glm::vec2; using glm::vec3;

const char* behaviourLabel(Behaviour b) {
    switch (b) {
        case Behaviour::Idle: return "standing";
        case Behaviour::Graze: return "grazing";
        case Behaviour::Drink: return "drinking at the shore";
        case Behaviour::Walk: return "walking";
        case Behaviour::Trot: return "trotting";
        case Behaviour::Alert: return "alert, head up";
        case Behaviour::Flee: return "running away";
        case Behaviour::Strike: return "striking at prey";
        case Behaviour::TakeOff: return "taking off";
        case Behaviour::Fly: return "in flight";
        case Behaviour::Land: return "landing";
        case Behaviour::Float: return "floating";
        case Behaviour::Swim: return "swimming";
        case Behaviour::Dabble: return "dabbling";
        case Behaviour::Peck: return "pecking";
        case Behaviour::Browse: return "feeding";
        case Behaviour::Scent: return "scenting the ground";
    }
    return "";
}
float behaviourMomentValue(Behaviour b) {
    switch (b) {
        case Behaviour::Strike: return .95f;
        case Behaviour::Fly: case Behaviour::TakeOff: case Behaviour::Land: return .9f;
        case Behaviour::Drink: return .8f;
        case Behaviour::Dabble: return .7f;
        case Behaviour::Alert: return .6f;
        case Behaviour::Trot: return .55f;
        case Behaviour::Browse: return .6f;   // an elephant's trunk at work
        case Behaviour::Scent: return .5f;
        case Behaviour::Graze: case Behaviour::Peck: return .45f;
        case Behaviour::Flee: return .4f;   // dramatic, but usually caused by us; the ethics row handles the rest
        case Behaviour::Walk: case Behaviour::Swim: return .35f;
        default: return .2f;
    }
}

bool Wildlife::init(assets::AssetCache& assets, world::World& world, uint64_t seed) {
    assets_ = &assets;
    world_ = &world;
    seed_ = seed;
    species_.reserve(16);   // animals keep pointers into this vector: it must never reallocate
    auto add = [&](const char* id, const char* name, const char* latin, Family fam, float w, float t, float r, float len, float rad) -> bool {
        const SenseProfile s = senseFor(id);          // one table for the game and the tests (behaviour.cpp)
        Species sp;
        sp.id = id; sp.name = name; sp.latin = latin; sp.family = fam;
        sp.walkSpeed = w; sp.trotSpeed = t; sp.runSpeed = r; sp.bodyLength = len; sp.bodyRadius = rad;
        sp.profile = &profileFor(id);                 // how this species reacts; Generic for the species not yet profiled
        sp.senses = applyProfile(s, *sp.profile);     // the profile sets the meter thresholds
        auto* model = assets.model(id);
        if (!model) return false;
        sp.rig.build(model);
        auto& R = sp.rig;
        sp.cIdle = R.findClip("Idle"); sp.cWalk = R.findClip("Walk"); sp.cTrot = R.findClip("Trot"); sp.cRun = R.findClip("Run");
        sp.cEat = R.findClip("Eat"); sp.cFly = R.findClip("Fly"); sp.cStrike = R.findClip("Strike"); sp.cFloat = R.findClip("Float");
        sp.cSwim = R.findClip("Swim"); sp.cDabble = R.findClip("Dabble"); sp.cPeck = R.findClip("Peck");
        std::string joints;
        for (auto& j : model->joints) joints += j.name + " ";
        logInfo("%s: head=%d neck=%d yawOff=%.2f ground=%.3f feet=%zu speeds:", id, R.head, R.neck, R.modelYawOffset, R.groundOffset, R.feet.size());
        for (size_t c = 0; c < model->clips.size(); c++) logInfo("   clip %-8s dur=%.2f groundSpeed=%.2f", model->clips[c].name.c_str(), model->clips[c].duration, R.clipGroundSpeed[c]);
        // Mammals get strand fur; antlers and the lower legs stay bare. Birds keep their painted plumage.
        if (fam == Family::Deer) sp.furLen = .016f;
        if (std::string(id) == "RedDeerHind" || std::string(id) == "RedDeerCalf") sp.coat = glm::vec3(.74f, .52f, .36f);
        if (fam == Family::Fox) sp.furLen = .022f;
        if (fam == Family::SmallMammal) sp.furLen = .024f;
        if (fam == Family::BigCat) sp.furLen = .013f;   // a lion's short coat (the mane is modelled); an elephant has bare skin
        if (fam == Family::Equid) sp.furLen = .007f;
        for (size_t j = 0; j < model->joints.size() && j < 32; j++) {
            const std::string& jn = model->joints[j].name;
            if (jn.find("Antler") != std::string::npos || jn.find("Paw") != std::string::npos || jn.find("Foot") != std::string::npos) sp.noFurMask |= 1u << j;
        }
        species_.push_back(std::move(sp));
        return true;
    };
    // Sense distances are gameplay tuning (senseFor in behaviour.cpp): one row per species, tuned separately.
    bool ok = true;
    ok &= add("RedDeerStag", "Red deer (stag)", "Cervus elaphus", Family::Deer, 1.45f, 3.2f, 8.5f, 1.9f, .55f);
    ok &= add("RedDeerHind", "Red deer (hind)", "Cervus elaphus", Family::Deer, 1.3f, 3.0f, 8.f, 1.5f, .42f);
    ok &= add("RedDeerCalf", "Red deer (calf)", "Cervus elaphus", Family::Deer, 1.15f, 2.7f, 7.f, 1.f, .3f);
    ok &= add("Fox", "Red fox", "Vulpes vulpes", Family::Fox, 1.05f, 2.5f, 6.2f, .8f, .22f);
    ok &= add("MountainHare", "Mountain hare", "Lepus timidus", Family::SmallMammal, .75f, 1.8f, 6.8f, .5f, .15f);
    ok &= add("Heron", "Grey heron", "Ardea cinerea", Family::Wader, .5f, .7f, 1.2f, .5f, .22f);
    ok &= add("Mallard", "Mallard", "Anas platyrhynchos", Family::Duck, .55f, .8f, 1.f, .4f, .16f);
    ok &= add("Ptarmigan", "Ptarmigan", "Lagopus muta", Family::GroundBird, .4f, .9f, 2.4f, .3f, .12f);
    // Safari wildlife, introduced on purpose: not native Highland species. Added after the others so that every existing
    // animal keeps its species index, its id and its place.
    ok &= add("Elephant", "African elephant", "Loxodonta africana", Family::Elephant, 1.15f, 2.4f, 5.2f, 4.2f, 1.05f);
    ok &= add("Lion", "Lion", "Panthera leo", Family::BigCat, .95f, 2.3f, 10.f, 2.0f, .38f);
    ok &= add("Zebra", "Plains zebra", "Equus quagga", Family::Equid, 1.3f, 3.1f, 11.f, 2.2f, .42f);
    if (!ok) return false;
    spawnAll();
    return true;
}

Animal& Wildlife::spawn(const char* id, vec2 at) {
    Species* sp = nullptr;
    for (auto& s : species_) if (s.id == id) sp = &s;
    Animal a;
    a.id = int(animals_.size()) + 1;
    a.sp = sp;
    a.rng = Pcg32(seed_ * 7919 + a.id);
    a.pos = at;
    a.home = at;
    a.yaw = a.rng.range(-3.14f, 3.14f);
    a.tint = a.rng.uniform();
    a.scale = a.rng.range(.96f, 1.05f);
    a.target = at;
    a.timer = a.rng.range(1.f, 4.f);
    a.y = world_->groundHeight(at);
    if (sp->family == Family::Duck) { a.behaviour = Behaviour::Float; a.anim.play(sp->cFloat, .01f); a.y = world::kWaterLevel; }
    else if (sp->family == Family::Wader) { a.behaviour = Behaviour::Idle; a.anim.play(sp->cIdle, .01f); }
    else if (sp->family == Family::BigCat) { a.behaviour = Behaviour::Idle; a.anim.play(sp->cIdle, .01f); }
    else if (sp->family == Family::Elephant) { a.behaviour = Behaviour::Browse; a.anim.play(sp->cEat, .01f); }
    else { a.behaviour = Behaviour::Graze; a.anim.play(sp->cEat >= 0 ? sp->cEat : sp->cIdle, .01f); }
    // Desynchronise loops across individuals.
    if (a.anim.clipA >= 0) a.anim.timeA = a.rng.uniform() * sp->rig.model->clips[a.anim.clipA].duration;
    animals_.push_back(a);
    return animals_.back();
}

static vec2 findNear(world::World& w, Pcg32& rng, vec2 around, float radius, float hMin, float hMax, float slopeMax, float forestMax = 1.f) {
    for (int i = 0; i < 8000; i++) {
        float a = rng.range(0.f, 6.283f), r = radius * std::sqrt(rng.uniform());
        vec2 p = around + vec2(std::cos(a), std::sin(a)) * r;
        if (!world::Reserve::contains(p, world::kSpawnInset)) continue;   // nothing spawns outside the reserve
        float h = w.groundHeight(p);
        if (h >= hMin && h <= hMax && w.terrain.slopeAt(p.x, p.y) <= slopeMax && w.terrain.maskAt(p.x, p.y).r <= forestMax && !w.blocked(p, .6f)) return p;
    }
    return world::Reserve::clamp(around, world::kSpawnInset);
}

// Like findNear, but reports failure instead of returning the centre, and lets the caller bound the effort.
static bool findNearTry(world::World& w, Pcg32& rng, vec2 around, float radius, float hMin, float hMax, float slopeMax, float forestMax, int tries, vec2& out) {
    for (int i = 0; i < tries; i++) {
        float a = rng.range(0.f, 6.283f), r = radius * std::sqrt(rng.uniform());
        vec2 p = around + vec2(std::cos(a), std::sin(a)) * r;
        if (!world::Reserve::contains(p, world::kAnimalInset + 8.f)) continue;
        float h = w.groundHeight(p);
        if (h >= hMin && h <= hMax && w.terrain.slopeAt(p.x, p.y) <= slopeMax && w.terrain.maskAt(p.x, p.y).r <= forestMax && !w.blocked(p, .6f)) { out = p; return true; }
    }
    return false;
}

void Wildlife::spawnAll() {
    Pcg32 rng(seed_ ^ 0xBEEF);
    auto& w = *world_;
    // Every group is placed around a spawn area of the 2 km x 2 km reserve (world/reserve.cpp); findNear rejects anything outside it.
    const world::SpawnAreas& A = world::spawnAreas();
    auto ctr = [](const world::SpawnArea& a) { return vec2(a.x, a.z); };

    // Main herd: open ground in the deer meadow, about 450 m from the player's start.
    vec2 herd = findNear(w, rng, ctr(A.herd), A.herd.radius, 2.f, 200.f, .035f, .08f);
    int lead = int(animals_.size());
    spawn("RedDeerHind", findNear(w, rng, herd, 14.f, 1.5f, 220.f, .06f, .2f));
    spawn("RedDeerStag", findNear(w, rng, herd + vec2(-18.f, 14.f), 12.f, 1.5f, 220.f, .06f, .2f));
    for (int i = 0; i < 3; i++) {
        Animal& f = spawn("RedDeerHind", findNear(w, rng, herd, 30.f, 1.5f, 220.f, .06f, .2f));
        f.leader = lead;
        f.followOffset = vec2(rng.range(-22.f, 22.f), rng.range(-22.f, 22.f));
    }
    for (int i = 0; i < 2; i++) {
        Animal& f = spawn("RedDeerCalf", findNear(w, rng, herd, 20.f, 1.5f, 220.f, .06f, .2f));
        f.leader = lead + 2 + i;  // each calf keeps to a hind
        f.followOffset = vec2(rng.range(-4.f, 4.f), rng.range(-4.f, 4.f));
    }
    animals_[lead + 1].leader = lead;
    animals_[lead + 1].followOffset = vec2(-24.f, 16.f);

    // A bachelor stag on the open heather in the north of the reserve.
    spawn("RedDeerStag", findNear(w, rng, ctr(A.bachelorStag), A.bachelorStag.radius, 2.f, 300.f, .05f, .1f));

    // Foxes: one on the pine edge near the start, one in the eastern wood.
    spawn("Fox", findNear(w, rng, ctr(A.foxWood), A.foxWood.radius, 2.f, 200.f, .08f));
    spawn("Fox", findNear(w, rng, ctr(A.foxEast), A.foxEast.radius, 2.f, 260.f, .08f));

    // Hares on the moor hummocks.
    for (int i = 0; i < 4; i++) spawn("MountainHare", findNear(w, rng, ctr(A.hares) + vec2(rng.range(-A.hares.radius, A.hares.radius), rng.range(-.8f * A.hares.radius, .8f * A.hares.radius)), 120.f, 3.f, 260.f, .07f, .1f));

    // Herons in the shallows.
    for (const world::SpawnArea* c : {&A.heronWest, &A.heronEast}) spawn("Heron", findNear(w, rng, ctr(*c), c->radius, -.42f, -.08f, .25f));
    // Mallards on open water in the bay.
    vec2 raftCenter = findNear(w, rng, ctr(A.mallards), A.mallards.radius, -3.f, -.5f, 1.f);
    // The first duck leads the flock; the others keep within a few metres of it (their own generator keeps every later spawn where it was).
    Pcg32 flockRng(seed_ ^ 0xD0C5);
    const int duckLead = int(animals_.size());
    vec2 duckPos[6];
    for (int i = 0; i < 6; i++) duckPos[i] = findNear(w, rng, raftCenter, 22.f, -5.f, -.3f, 1.f);
    {   // Sprint 3 found two defects in the original placement. (1) When the water near the raft is deeper than 5 m or the area is empty the
        // fallback puts the whole flock on one point (six ducks stacked). (2) The raft sat 50 m or more from any ground a walker can stand
        // on (the player wades to 0.7 m), so the flock could never be approached or disturbed. Re-place it loosely on open water that has a
        // wadable shore 10-34 m away. The original draws above stay in place so every later spawn (the ptarmigan) is where it was.
        auto nearShore = [&](vec2 p) {
            for (int k = 0; k < 24; k++)
                for (float d = 10.f; d <= 34.f; d += 4.f) {
                    vec2 q = p + vec2(std::cos(float(k) * .2618f), std::sin(float(k) * .2618f)) * d;
                    float h = w.groundHeight(q);
                    if (h >= -.5f && h <= .8f && world::Reserve::contains(q, world::kPlayerInset)) return true;
                }
            return false;
        };
        bool stacked = true;
        for (int i = 1; i < 6; i++) if (glm::distance(duckPos[i], duckPos[0]) > 1.f) stacked = false;
        if (stacked || !nearShore(raftCenter)) {
            Pcg32 r2(seed_ ^ 0x0DDC);
            vec2 c;
            bool found = false;
            // Search outward from the original area in rings of 70 m until open water with a wadable shore close by turns up (in the
            // reserve's loch the nearest such water is about 330 m from the original area, which lies in the middle of the deep bay).
            for (float inner = 0.f; inner < 700.f && !found; inner += 70.f)
                for (int tries = 0; tries < 6000 && !found; tries++) {
                    float ang = r2.range(0.f, 6.283f), rr = std::sqrt(r2.range(inner * inner, (inner + 70.f) * (inner + 70.f)));
                    vec2 p = ctr(A.mallards) + vec2(std::cos(ang), std::sin(ang)) * rr;
                    if (!world::Reserve::contains(p, world::kAnimalInset + 8.f)) continue;
                    float h = w.groundHeight(p);
                    if (h < -20.f || h > -.6f) continue;   // the loch is up to 16 m deep here (the terrain clamps it at -16)
                    if (nearShore(p)) { c = p; found = true; }
                }
            if (std::getenv("WL_DEBUG_RAFT")) {   // diagnosis only: height map around the mallard area, one character per 30 m (. wadable, ~ shallow, # deep, ^ land above 1 m)
                for (int zz = -14; zz <= 14; zz++) {
                    std::string row;
                    for (int xx = -20; xx <= 20; xx++) {
                        vec2 p = ctr(A.mallards) + vec2(float(xx) * 30.f, float(zz) * 30.f);
                        float h = w.groundHeight(p);
                        row += h > 1.f ? '^' : h > -.5f ? '.' : h > -3.f ? '~' : '#';
                    }
                    logInfo("RAFTMAP z=%5.0f %s", ctr(A.mallards).y + float(zz) * 30.f, row.c_str());
                }
            }
            logInfo("Mallard raft: original at (%.0f,%.0f) ground %.2f, stacked=%d, relocated=%d%s", raftCenter.x, raftCenter.y, w.groundHeight(raftCenter), int(stacked), int(found), found ? "" : " (no water with a wadable shore found in the area)");
            if (found) {
                raftCenter = c;
                for (int i = 0; i < 6; i++) {
                    bool ok = false;
                    for (int tries = 0; tries < 40 && !ok; tries++) {
                        vec2 q;
                        if (!findNearTry(w, r2, c, 14.f, -60.f, -.4f, 1.f, 1.f, 400, q)) break;
                        ok = true;
                        for (int j = 0; j < i; j++) if (glm::distance(q, duckPos[j]) < 2.2f) ok = false;
                        if (ok) duckPos[i] = q;
                    }
                    if (!ok) duckPos[i] = c + vec2(2.5f * float(i), 0.f);
                }
            }
        }
    }
    for (int i = 0; i < 6; i++) {
        Animal& d = spawn("Mallard", duckPos[i]);
        if (i > 0) { d.leader = duckLead; d.followOffset = vec2(flockRng.range(-9.f, 9.f), flockRng.range(-9.f, 9.f)); }
    }

    // Ptarmigan high on the north-west hillside, the only ground above 200 m in the reserve.
    vec2 ptarm = findNear(w, rng, ctr(A.ptarmigan), A.ptarmigan.radius, 200.f, 560.f, .34f);
    for (int i = 0; i < 4; i++) spawn("Ptarmigan", findNear(w, rng, ptarm, 14.f, 100.f, 600.f, .36f));
    spawnSafari();
    logInfo("Spawned %zu animals", animals_.size());
}

// Elephants, lions and zebras: introduced safari wildlife, each group on its own designated ground (world/reserve.cpp). They are
// placed from a separate generator, after everything else, so the eight Highland species stand exactly where they always did.
void Wildlife::spawnSafari() {
    Pcg32 rng(seed_ ^ 0x5AFA21ull);
    auto& w = *world_;
    const world::SpawnAreas& A = world::spawnAreas();
    auto ctr = [](const world::SpawnArea& a) { return vec2(a.x, a.z); };
    auto report = [&](const char* what, int first, int count) {
        for (int i = first; i < first + count; i++) {
            const Animal& a = animals_[size_t(i)];
            logInfo("Safari %-8s id %2d at (%.0f, %.0f), ground %.1f m, wood %.2f, scale %.2f", what, a.id, a.pos.x, a.pos.y, w.groundHeight(a.pos), w.terrain.maskAt(a.pos.x, a.pos.y).r, a.scale);
        }
    };
    {   // Elephants: a cow, a younger animal and a calf on open ground beside the loch.
        const vec2 c = findNear(w, rng, ctr(A.elephants), A.elephants.radius, 1.2f, 16.f, .07f, .12f);
        const int lead = int(animals_.size());
        spawn("Elephant", findNear(w, rng, c, 9.f, .8f, 18.f, .09f, .25f)).scale = 1.f;
        {
            Animal& y = spawn("Elephant", findNear(w, rng, c + vec2(10.f, 7.f), 8.f, .8f, 18.f, .09f, .25f));
            y.scale = .84f; y.leader = lead; y.followOffset = vec2(10.f, 7.f);
        }
        {
            Animal& calf = spawn("Elephant", findNear(w, rng, c + vec2(-5.f, 5.f), 6.f, .8f, 18.f, .09f, .25f));
            calf.scale = .5f; calf.leader = lead; calf.followOffset = vec2(-5.f, 4.5f);
        }
        report("elephant", lead, 3);
    }
    {   // Lions: two males keeping company on the open heath in the east.
        const vec2 c = findNear(w, rng, ctr(A.lions), A.lions.radius, 2.f, 320.f, .05f, .06f);
        const int lead = int(animals_.size());
        spawn("Lion", findNear(w, rng, c, 9.f, 1.5f, 330.f, .07f, .2f));
        {
            Animal& b = spawn("Lion", findNear(w, rng, c + vec2(11.f, -7.f), 8.f, 1.5f, 330.f, .07f, .2f));
            b.scale *= .9f; b.leader = lead; b.followOffset = vec2(11.f, -7.f);
        }
        report("lion", lead, 2);
    }
    {   // Zebras: a herd of six on the south-west plain. One leads; the rest keep loose station around it; the foal keeps to a mare.
        const vec2 c = findNear(w, rng, ctr(A.zebras), A.zebras.radius, 2.f, 320.f, .04f, .05f);
        const int lead = int(animals_.size());
        spawn("Zebra", findNear(w, rng, c, 8.f, 1.5f, 330.f, .06f, .15f));
        for (int i = 0; i < 4; i++) {
            const vec2 off(rng.range(-17.f, 17.f), rng.range(-17.f, 17.f));
            Animal& z = spawn("Zebra", findNear(w, rng, c + off, 7.f, 1.5f, 330.f, .06f, .15f));
            z.leader = lead; z.followOffset = off;
        }
        {
            Animal& foal = spawn("Zebra", findNear(w, rng, c + vec2(4.f, 3.f), 6.f, 1.5f, 330.f, .06f, .15f));
            foal.scale = .64f; foal.leader = lead + 1; foal.followOffset = vec2(2.5f, 2.f);
        }
        report("zebra", lead, 6);
    }
}

bool Wildlife::shoreTarget(Animal& a, float radius, vec2& out) {
    for (int i = 0; i < 48; i++) {
        float ang = a.rng.range(0.f, 6.283f), r = radius * (.15f + .85f * a.rng.uniform());
        vec2 q = a.pos + vec2(std::cos(ang), std::sin(ang)) * r;
        if (!world::Reserve::contains(q, world::kAnimalInset + 8.f)) continue;
        float h = world_->groundHeight(q);
        if (h > -.2f && h < .3f && world_->terrain.slopeAt(q.x, q.y) < .2f && !world_->blocked(q, 1.5f)) { out = q; return true; }
    }
    return false;
}

void Wildlife::playLocomotion(Animal& a, int clip, float speed) {
    if (clip < 0) return;
    const auto& rig = a.sp->rig;
    float natural = rig.clipGroundSpeed[clip] * a.scale;
    // Where the measured foot speed of the Run clip is unusable (the hare's reads 0.00) the profile supplies it.
    if (clip == a.sp->cRun && a.sp->profile && a.sp->profile->runClipSpeed > 0.f) natural = a.sp->profile->runClipSpeed * a.scale;
    // Up to 3x: the calf's run clip needs 2.8x to keep pace with its mother (the old limit of 2.4x left its feet sliding).
    float rate = natural > .05f ? std::clamp(speed / natural, .45f, 3.f) : 1.f;
    a.anim.play(clip, .3f, rate);
}

void Wildlife::setBehaviour(Animal& a, Behaviour b, float duration) {
    a.behaviour = b;
    a.timer = duration;
    Species& s = *a.sp;
    switch (b) {
        case Behaviour::Idle: a.anim.play(s.cIdle, .4f, a.rng.range(.85f, 1.1f)); break;
        case Behaviour::Alert: a.anim.play(s.cIdle >= 0 ? s.cIdle : s.cFloat, .25f, .6f); break;   // a duck has no Idle clip: it floats, head up
        case Behaviour::Graze: case Behaviour::Drink: case Behaviour::Browse: case Behaviour::Scent: a.anim.play(s.cEat >= 0 ? s.cEat : s.cIdle, .55f, a.rng.range(.85f, 1.1f)); break;
        case Behaviour::Peck: a.anim.play(s.cPeck, .35f); break;
        case Behaviour::Strike: a.anim.play(s.cStrike, .18f, 1.f, false); break;
        case Behaviour::Float: a.anim.play(s.cFloat, .4f); break;
        case Behaviour::Dabble: a.anim.play(s.cDabble, .3f, 1.f, false); break;
        case Behaviour::Swim: a.anim.play(s.cSwim, .3f); break;
        case Behaviour::Fly: case Behaviour::TakeOff: case Behaviour::Land: a.anim.play(s.cFly, .2f); break;
        default: break;
    }
}

vec2 Wildlife::pickWanderTarget(Animal& a, float radius) {
    for (int i = 0; i < 12; i++) {
        float ang = a.rng.range(0.f, 6.283f), r = radius * (.3f + .7f * a.rng.uniform());
        vec2 p = a.home + vec2(std::cos(ang), std::sin(ang)) * r;
        float h = world_->groundHeight(p);
        const Family f = a.sp->family;
        bool woodsOk = f != Family::Deer && f != Family::SmallMammal && f != Family::Elephant && f != Family::BigCat && f != Family::Equid;   // the big animals keep to open ground
        if (h > 1.f && world_->terrain.slopeAt(p.x, p.y) < .07f && (woodsOk || world_->terrain.maskAt(p.x, p.y).r < .3f)) return p;
    }
    return a.home;
}

void Wildlife::moveToward(Animal& a, vec2 goal, float speed, float dt, bool avoidWater, float accel, float turnOverride) {
    vec2 d = goal - a.pos;
    float l = glm::length(d);
    if (l < 1e-3f) { a.speed = 0; return; }
    vec2 dir = world_->steer(a.pos, d / l, a.sp->bodyRadius, avoidWater);
    // Separation from others keeps herd members from walking through each other.
    for (auto& o : animals_) {
        if (o.id == a.id || o.flightH > 0.f) continue;
        vec2 away = a.pos - o.pos;
        float dd = glm::length(away), rr = a.sp->bodyRadius + o.sp->bodyRadius + .6f;
        if (dd < rr && dd > 1e-3f) dir += away / dd * (rr - dd) / rr * 1.4f;
    }
    if (glm::length(dir) > 1e-3f) dir = glm::normalize(dir);
    a.targetYaw = std::atan2(dir.x, dir.y);
    // Turn first, then accelerate: quadrupeds should not moonwalk or strafe.
    float dy = std::remainder(a.targetYaw - a.yaw, 6.2831853f);
    float turnRate = turnOverride > 0.f ? turnOverride : 2.1f - std::min(speed, 8.f) * .12f;
    a.yaw += std::clamp(dy, -turnRate * dt, turnRate * dt);
    vec2 fwd(std::sin(a.yaw), std::cos(a.yaw));
    float align = std::clamp(glm::dot(fwd, dir), 0.15f, 1.f);
    float targetSpeed = speed * align;
    if (accel > 0.f) a.speed += std::clamp(targetSpeed - a.speed, -accel * 1.5f * dt, accel * dt);
    else a.speed += std::clamp(targetSpeed - a.speed, -speed * 1.6f * dt, speed * 1.2f * dt);
    a.vel = fwd * a.speed;
    a.pos += a.vel * dt;
    a.pos = world_->pushOut(a.pos, a.sp->bodyRadius);
}

bool Wildlife::withdrawGoal(Animal& a, vec2 toDir, vec2& out) {
    const Family fam = a.sp->family;
    if (fam == Family::GroundBird) {
        out = world::Reserve::clamp(a.pos - toDir * 24.f, world::kAnimalInset + 6.f);
        return true;
    }
    // Herons wade in the shallows and ducks swim on open water; neither goes anywhere that is not theirs.
    const float hMin = fam == Family::Wader ? -.45f : -60.f, hMax = fam == Family::Wader ? .45f : -.45f;
    static const float fan[7] = {0.f, .35f, -.35f, .7f, -.7f, 1.05f, -1.05f};
    static const float reach[3] = {25.f, 18.f, 12.f};
    for (float r : reach)
        for (float f : fan) {
            float c = std::cos(f), sn = std::sin(f);
            vec2 d(-toDir.x * c + toDir.y * sn, -toDir.x * sn - toDir.y * c);   // away from the intruder, rotated by f
            vec2 q = a.pos + d * r;
            if (!world::Reserve::contains(q, world::kAnimalInset + 8.f)) continue;
            float h = world_->groundHeight(q);
            if (h < hMin || h > hMax || world_->blocked(q, .6f)) continue;
            // The straight path there must stay in the same ground too (a heron must not wade through deep water, a duck must not cross land).
            bool ok = true;
            for (float t = .25f; t < 1.f && ok; t += .25f) {
                float hh = world_->groundHeight(glm::mix(a.pos, q, t));
                if (hh < hMin - .1f || hh > hMax + .6f) ok = false;
            }
            if (!ok) continue;
            out = q;
            return true;
        }
    return false;
}

void Wildlife::beginFlight(Animal& a, int idx, vec2 toDir) {
    Species& s = *a.sp;
    auto& w = *world_;
    const BehaviourProfile& prof = *s.profile;
    const int lead = a.leader >= 0 ? a.leader : idx;
    Animal& L = animals_[lead];
    const bool leaderAirborne = L.behaviour == Behaviour::TakeOff || L.behaviour == Behaviour::Fly || L.behaviour == Behaviour::Land;
    vec2 goal(0);
    bool have = false;
    if (prof.flockAlarm && L.flightGoalSet && (leaderAirborne || L.brain.mode == BrainMode::Fleeing)) {   // the flock is already going somewhere: go there too
        goal = L.flightGoal + (a.leader >= 0 ? a.followOffset * .6f : vec2(0));
        have = true;
    }
    if (!have) {
        const vec2 away = -toDir;
        // The flight is meant to end at the landing place, a little short of the distance at which the Brain would end it.
        const float dist = std::max(prof.escapeDistance * .8f, 40.f);
        static const float fan[8] = {0.f, .4f, -.4f, .8f, -.8f, 1.2f, -1.2f, 1.6f};
        float hMin = 100.f, hMax = 600.f, slope = .36f, forest = .1f;     // ground birds come down on open hillside
        if (s.family == Family::Wader) { hMin = -.42f; hMax = -.08f; slope = .25f; forest = 1.f; }
        else if (s.family == Family::Duck) { hMin = -60.f; hMax = -.6f; slope = 1.f; forest = 1.f; }
        for (float scale : {1.f, .65f, 1.5f})
            for (int k = 0; k < 8 && !have; k++) {
                float c = std::cos(fan[k]), sn = std::sin(fan[k]);
                vec2 dir(away.x * c - away.y * sn, away.x * sn + away.y * c);
                vec2 centre = world::Reserve::clamp(a.pos + dir * dist * scale, world::kAnimalInset + 12.f);
                have = findNearTry(w, a.rng, centre, 22.f, hMin, hMax, slope, forest, 260, goal);
            }
        if (!have) {   // nothing suitable in reach: go to where another bird of the species already is (its place was checked when it landed)
            float best = 1e9f;
            for (auto& o : animals_)
                if (o.id != a.id && o.sp == a.sp && o.flightH <= 0.f && glm::distance(o.pos, a.pos) > 20.f && glm::distance(o.pos, a.pos) < best) { best = glm::distance(o.pos, a.pos); goal = o.pos + vec2(5.f, 4.f); have = true; }
        }
        if (!have) goal = world::Reserve::clamp(a.pos + away * dist, world::kAnimalInset + 12.f);   // last resort: straight away (landing is then checked below)
        if (prof.flockAlarm) { L.flightGoal = goal; L.flightGoalSet = true; if (a.leader >= 0) goal += a.followOffset * .6f; }
    }
    a.target = goal;
    setBehaviour(a, Behaviour::TakeOff, 1.2f);
}

void Wildlife::updateAnimal(Animal& a, int idx, const PlayerInfo& p, float dt) {
    Species& s = *a.sp;
    auto& w = *world_;
    vec3 toPlayer3 = p.pos - vec3(a.pos.x, a.y, a.pos.y);
    vec2 toPlayer(toPlayer3.x, toPlayer3.z);
    a.distToPlayer = glm::length(toPlayer);
    vec2 fwd(std::sin(a.yaw), std::cos(a.yaw));
    vec2 toDir = a.distToPlayer > 1e-3f ? toPlayer / a.distToPlayer : fwd;

    Stimulus st;
    st.distance = a.distToPlayer;
    st.playerSpeed = p.speed;
    st.crouched = p.crouched;
    st.viewCos = glm::dot(fwd, toDir);
    // Wind blows along env.windDir; scent reaches the animal if the player is upwind of it.
    st.windFromPlayer = glm::dot(-toDir, w.env.windDir);
    st.lineOfSight = true;
    if (a.distToPlayer < 200.f) {
        // Coarse occlusion: terrain between the two.
        for (float t = .25f; t < 1.f; t += .25f) {
            vec2 q = glm::mix(a.pos, vec2(p.pos.x, p.pos.z), t);
            float ray = glm::mix(a.y + 1.2f, p.pos.y, t);
            if (w.groundHeight(q) > ray) { st.lineOfSight = false; break; }
        }
    }
    // A flock shares its alarm: a bird counts the loudest mate within 45 m (scaled by the coupling) as its own disturbance, so the
    // whole flock grows wary together. (Pure rule: sharedAlarmLevel in behaviour.hpp.)
    if (s.profile->flockAlarm) {
        float loud = 0.f;
        for (auto& o : animals_)
            if (o.id != a.id && o.sp == a.sp && glm::distance(o.pos, a.pos) < 45.f) loud = std::max(loud, o.dist.level);
        a.dist.level = sharedAlarmLevel(a.dist.level, loud, s.profile->flockCoupling);
    }
    Awareness before = a.dist.awareness;
    stepDisturbance(a.dist, s.senses, st, dt);
    Awareness now = a.dist.awareness;
    // ...and a flock flushes together: when a mate has just taken off, every bird that is still on the water goes with it. Birds that
    // are already recovering from their own flight are left alone, so a flock does not keep lifting off again as the members land.
    if (s.profile->flockAlarm && now != Awareness::Flee) {
        for (auto& o : animals_)
            if (o.id != a.id && o.sp == a.sp && glm::distance(o.pos, a.pos) < 45.f && joinsFlush(a.brain, o.brain)) {
                a.dist.awareness = now = Awareness::Flee;
                a.dist.level = std::max(a.dist.level, s.senses.fleeAt + .01f);
                a.dist.fleeTimer = o.dist.fleeTimer;
                break;
            }
    }

    // Followers share their leader's flight: red deer herds move off together.
    if (a.leader >= 0 && !s.profile->flockAlarm && animals_[a.leader].dist.awareness == Awareness::Flee && now != Awareness::Flee) {
        a.dist.awareness = now = Awareness::Flee;
        a.dist.level = std::max(a.dist.level, .86f);
        a.dist.fleeTimer = animals_[a.leader].dist.fleeTimer;
    }

    bool flying = a.sp->family == Family::Wader || a.sp->family == Family::Duck || a.sp->family == Family::GroundBird;
    const BehaviourProfile& prof = *s.profile;
    const bool reactive = prof.style != ReactionStyle::Generic;   // red deer, mountain hare, fox: the Brain decides (below)
    if (reactive) {
        // handled by the Brain after the family helpers are defined
    } else if (now == Awareness::Flee && before != Awareness::Flee) {
        if (flying) {
            setBehaviour(a, Behaviour::TakeOff, 1.2f);
            // Birds relocate along the shore or further uphill.
            float ang = std::atan2(-toDir.x, -toDir.y) + a.rng.range(-.5f, .5f);
            vec2 awayV(std::sin(ang), std::cos(ang));
            a.target = world::Reserve::clamp(a.pos + awayV * a.rng.range(90.f, 160.f), world::kAnimalInset + 12.f);   // birds relocate within the reserve
        } else {
            setBehaviour(a, Behaviour::Flee, a.dist.fleeTimer);
        }
    } else if (now == Awareness::Alert && a.behaviour != Behaviour::Alert && a.behaviour != Behaviour::Flee && a.behaviour != Behaviour::Fly && a.behaviour != Behaviour::TakeOff && a.behaviour != Behaviour::Land) {
        setBehaviour(a, Behaviour::Alert, 2.f);
        a.speed = 0;
    }
    // --- behaviour by family ---
    a.timer -= dt;
    auto chooseGroundNext = [&]() {
        float r = a.rng.uniform();
        Family fam = s.family;
        if (a.leader >= 0) {
            // Followers graze near an offset from their leader, walking when they fall behind.
            Animal& L = animals_[a.leader];
            vec2 goal = L.pos + a.followOffset;
            float gap = glm::distance(a.pos, goal);
            if (gap > 11.f) {
                a.target = goal;
                a.behaviour = gap > 32.f ? Behaviour::Trot : Behaviour::Walk;
                a.timer = 20.f;
            } else if (r < .65f) setBehaviour(a, fam == Family::Elephant ? Behaviour::Browse : fam == Family::BigCat ? Behaviour::Idle : Behaviour::Graze, a.rng.range(5.f, 13.f));
            else setBehaviour(a, Behaviour::Idle, a.rng.range(2.f, 5.f));
            return;
        }
        if (fam == Family::GroundBird) {
            if (r < .55f) setBehaviour(a, Behaviour::Peck, a.rng.range(2.f, 5.f));
            else if (r < .8f) setBehaviour(a, Behaviour::Idle, a.rng.range(1.5f, 4.f));
            else { a.target = pickWanderTarget(a, 16.f); a.behaviour = Behaviour::Walk; a.timer = 10.f; }
        } else if (fam == Family::Fox) {
            // A fox covers ground: long walks and trots, short pauses to forage.
            if (r < .28f) setBehaviour(a, Behaviour::Graze, a.rng.range(3.f, 6.f));
            else if (r < .42f) setBehaviour(a, Behaviour::Idle, a.rng.range(2.f, 4.f));
            else {
                a.target = pickWanderTarget(a, 170.f);
                a.behaviour = a.rng.uniform() < .4f ? Behaviour::Trot : Behaviour::Walk;
                a.timer = 28.f;
            }
        } else if (fam == Family::SmallMammal) {
            if (r < .5f) setBehaviour(a, Behaviour::Graze, a.rng.range(4.f, 9.f));
            else if (r < .78f) setBehaviour(a, Behaviour::Idle, a.rng.range(2.f, 6.f));
            else { a.target = pickWanderTarget(a, 26.f); a.behaviour = Behaviour::Walk; a.timer = 14.f; }
        } else if (fam == Family::Elephant) {
            // An elephant feeds for most of the day, drifts over its ground, and goes down to the water to drink.
            vec2 shore;
            if (r < .46f) setBehaviour(a, Behaviour::Browse, a.rng.range(9.f, 16.f));
            else if (r < .62f) setBehaviour(a, Behaviour::Idle, a.rng.range(4.f, 9.f));
            else if (r < .82f && shoreTarget(a, 130.f, shore)) { a.target = shore; a.behaviour = Behaviour::Walk; a.timer = 110.f; }
            else { a.target = pickWanderTarget(a, 45.f); a.behaviour = Behaviour::Walk; a.timer = 45.f; }
        } else if (fam == Family::BigCat) {
            // A lion does very little by day: it stands and looks about, patrols its ground at a slow walk, now and then noses at a scent.
            if (r < .46f) setBehaviour(a, Behaviour::Idle, a.rng.range(7.f, 15.f));
            else if (r < .58f) setBehaviour(a, Behaviour::Scent, a.rng.range(4.f, 7.f));
            else { a.target = pickWanderTarget(a, 80.f); a.behaviour = a.rng.uniform() < .12f ? Behaviour::Trot : Behaviour::Walk; a.timer = 40.f; }
        } else if (fam == Family::Equid) {
            // The lead zebra grazes, lifts its head to look, and every so often moves the herd on to fresh grass.
            if (r < .56f) setBehaviour(a, Behaviour::Graze, a.rng.range(8.f, 16.f));
            else if (r < .72f) setBehaviour(a, Behaviour::Idle, a.rng.range(3.f, 6.f));
            else { a.target = pickWanderTarget(a, 70.f); a.behaviour = a.rng.uniform() < .18f ? Behaviour::Trot : Behaviour::Walk; a.timer = 34.f; }
        } else {  // deer leader
            if (r < .55f) setBehaviour(a, Behaviour::Graze, a.rng.range(9.f, 18.f));
            else if (r < .72f) setBehaviour(a, Behaviour::Idle, a.rng.range(3.f, 7.f));
            else {
                // Occasionally lead the herd down to drink at the loch; otherwise wander over the moor.
                float h = w.groundHeight(a.pos);
                if (r > .9f && h < 22.f) {
                    vec2 toLoch = glm::normalize(world::lochCenter() - a.pos);
                    a.target = a.pos + toLoch * 90.f;
                    a.behaviour = Behaviour::Walk;
                    a.timer = 45.f;
                    a.home = a.target;
                } else {
                    a.target = pickWanderTarget(a, 75.f);
                    a.behaviour = a.rng.uniform() < .12f ? Behaviour::Trot : Behaviour::Walk;
                    a.timer = 32.f;
                }
            }
        }
    };

    // Head turns toward the player while alert; a relaxed animal looks up occasionally.
    float wantLook = a.behaviour == Behaviour::Alert ? 1.f : 0.f;

    // --- reactive species: the Brain turns the disturbance meter into this species' reaction (behaviour.hpp) ---
    if (reactive) {
        BrainInput bi;
        bi.awareness = now;
        bi.level = a.dist.level;
        bi.dt = dt;
        bi.fleeRun = glm::distance(a.pos, a.fleeOrigin);
        BrainOutput o = brainStep(a.brain, prof, bi);
        // A flyer that has taken off (or is coming down) is driven by the flight states below, not by the ground reactions.
        auto airborne = [&]() { return a.behaviour == Behaviour::TakeOff || a.behaviour == Behaviour::Fly || a.behaviour == Behaviour::Land; };
        if (o.flightStarted) {
            a.fleeOrigin = a.pos; a.fleeT = 0.f;
            if (flying) beginFlight(a, idx, toDir);
            else setBehaviour(a, Behaviour::Flee, 999.f);
        }
        if (o.flightEndedEarly) {   // it has run far enough: the meter is eased down so it does not bolt again at once
            a.dist.awareness = Awareness::Alert;
            a.dist.level = std::min(a.dist.level, prof.fleeAt * .9f);
            now = Awareness::Alert;
        }
        auto relaxedNext = [&]() {
            if (s.family == Family::Duck) setBehaviour(a, Behaviour::Float, 2.f);
            else if (s.family == Family::Wader) setBehaviour(a, Behaviour::Idle, a.rng.range(4.f, 10.f));
            else chooseGroundNext();   // back to grazing, wandering or foraging
        };
        if (flying && airborne() && o.mode != BrainMode::Fleeing) {
            // The Brain says the flight is over (far enough, or the meter fell): come down where it is.
            if (a.behaviour != Behaviour::Land) setBehaviour(a, Behaviour::Land, 20.f);
        } else switch (o.mode) {
            case BrainMode::Watching: case BrainMode::Recovering:
                if (a.behaviour != Behaviour::Alert) setBehaviour(a, Behaviour::Alert, 2.f);
                a.timer = 2.f;   // the Brain decides when it relaxes, not the timer
                break;
            case BrainMode::Withdrawing: {
                vec2 goal;
                bool have = true;
                Behaviour want = o.gait == Gait::Trot ? Behaviour::Trot : Behaviour::Walk;
                if (s.family == Family::Duck) {
                    want = Behaviour::Swim;
                    const Animal* L = a.leader >= 0 ? &animals_[a.leader] : nullptr;
                    if (L && L->brain.mode == BrainMode::Withdrawing && L->behaviour == Behaviour::Swim) goal = L->target + a.followOffset;   // swim off with the leader
                    else have = withdrawGoal(a, toDir, goal);
                } else if (s.family == Family::Wader) {
                    have = withdrawGoal(a, toDir, goal);   // wade away through the shallows, or stay and watch if there is no way to
                } else {
                    goal = world::Reserve::clamp(a.pos - toDir * 30.f, world::kAnimalInset + 6.f);   // away from the intruder
                }
                if (!have) {   // nowhere to go: keep watching
                    if (a.behaviour != Behaviour::Alert) setBehaviour(a, Behaviour::Alert, 2.f);
                    a.timer = 2.f;
                    break;
                }
                if (a.behaviour != want || a.timer <= 0.f || glm::distance(a.pos, a.target) < 1.5f) { setBehaviour(a, want, 30.f); a.target = goal; }
                else if (s.family != Family::Duck && s.family != Family::Wader) a.target = goal;
                a.timer = 30.f;
                break;
            }
            case BrainMode::Fleeing:
                if (flying) {
                    if (!airborne()) {   // the flight is already over (it landed short of the distance): ease the meter so the Brain lets it settle
                        a.dist.awareness = Awareness::Alert;
                        a.dist.level = std::min(a.dist.level, prof.fleeAt * .9f);
                        if (a.behaviour != Behaviour::Alert) setBehaviour(a, Behaviour::Alert, 2.f);
                    }
                    break;
                }
                if (a.behaviour != Behaviour::Flee) setBehaviour(a, Behaviour::Flee, 999.f);
                a.timer = 999.f;
                break;
            case BrainMode::Calm:
                if (o.relaxed) relaxedNext();
                break;
        }
        wantLook = o.lookWeight;
    }
    a.lookWeight += (wantLook - a.lookWeight) * std::min(1.f, dt * 3.f);

    if (reactive && a.behaviour == Behaviour::Land) {
        // The three profiled birds do not come down just anywhere: a heron needs shallows or shore, a duck open water, a ptarmigan clear
        // ground. If the Brain ended the flight over unsuitable ground the bird glides on, at hover height, toward the landing place it
        // chose at take-off. (Done before the Land case lowers it, so it can never touch down on the unsuitable spot.)
        const float h = w.groundHeight(a.pos);
        const bool bad = (s.family == Family::Wader && (h < -.55f || h > .6f)) || (s.family == Family::Duck && h > -.5f) ||
                         (s.family == Family::GroundBird && (w.blocked(a.pos, s.bodyRadius * .6f) || w.terrain.slopeAt(a.pos.x, a.pos.y) > .55f));
        if (bad && a.fleeT < 45.f) {   // (fleeT counts the gliding time; after 45 s the bird takes what it has rather than circle for ever)
            a.fleeT += dt;
            a.flightH = std::max(a.flightH, 1.2f);
            a.timer = 3.f;
            a.speed = std::max(a.speed, 4.f);
            a.yaw += std::clamp(std::remainder(std::atan2(a.target.x - a.pos.x, a.target.y - a.pos.y) - a.yaw, 6.2831853f), -1.2f * dt, 1.2f * dt);
        }
    }

    switch (a.behaviour) {
        case Behaviour::Idle: case Behaviour::Graze: case Behaviour::Peck: case Behaviour::Drink: case Behaviour::Browse: case Behaviour::Scent:
            a.speed = std::max(0.f, a.speed - dt * 2.f);
            if (a.speed > 0) { a.pos += vec2(std::sin(a.yaw), std::cos(a.yaw)) * a.speed * dt; }
            a.vel = vec2(0);
            if (a.timer <= 0) {
                if (s.family == Family::Wader) {
                    float r = a.rng.uniform();
                    if (r < .4f) setBehaviour(a, Behaviour::Idle, a.rng.range(6.f, 16.f));
                    else if (r < .72f) { setBehaviour(a, Behaviour::Strike, s.rig.model->clips[s.cStrike].duration); }
                    else {
                        // Stalk along the shallows.
                        vec2 t = a.home;
                        for (int i = 0; i < 16; i++) {
                            vec2 q = a.home + vec2(a.rng.range(-20.f, 20.f), a.rng.range(-20.f, 20.f));
                            float h = w.groundHeight(q);
                            if (h > -.45f && h < -.05f) { t = q; break; }
                        }
                        a.target = t; a.behaviour = Behaviour::Walk; a.timer = 20.f;
                    }
                } else {
                    chooseGroundNext();
                }
            }
            break;
        case Behaviour::Alert:
            // Hold still and look. Calm again once the disturbance decays.
            a.speed = std::max(0.f, a.speed - dt * 3.f);
            a.vel = vec2(0);
            {
                float dy = std::remainder(std::atan2(toDir.x, toDir.y) - a.yaw, 6.2831853f);
                if (std::abs(dy) > 1.3f) a.yaw += std::clamp(dy, -.7f * dt, .7f * dt);  // shuffle round if the player is behind
                else if (s.family == Family::Elephant && std::abs(dy) > .2f) a.yaw += std::clamp(dy, -.35f * dt, .35f * dt);   // an elephant turns to face what bothers it
            }
            if (!reactive && now == Awareness::Calm && a.timer <= 0) {
                if (s.family == Family::Duck) setBehaviour(a, Behaviour::Float, 2.f);
                else if (s.family == Family::Wader) setBehaviour(a, Behaviour::Idle, 4.f);
                else chooseGroundNext();
            }
            break;
        case Behaviour::Walk: case Behaviour::Trot: {
            float sp = a.behaviour == Behaviour::Trot ? s.trotSpeed : s.walkSpeed;
            if (reactive && a.brain.mode == BrainMode::Withdrawing) sp = prof.withdrawSpeed;   // the profile's pace while moving off warily
            int clip = a.behaviour == Behaviour::Trot && s.cTrot >= 0 ? s.cTrot : s.cWalk;
            if (a.leader >= 0 && a.behaviour != Behaviour::Alert) a.target = animals_[a.leader].pos + a.followOffset;
            bool wading = s.family == Family::Wader;
            // An elephant on its way to drink (its target is at the water's edge) may walk into the shallows; nothing else does.
            const bool toWater = s.family == Family::Elephant && a.leader < 0 && w.groundHeight(a.target) < .5f;
            const vec2 before = a.pos;
            moveToward(a, a.target, sp, dt, !(wading || toWater));
            if (wading && reactive && w.groundHeight(a.pos) < -.5f) { a.pos = before; a.speed = 0.f; a.timer = 0.f; }   // a heron stops where the water gets too deep
            if (toWater && w.groundHeight(a.pos) < -.3f) { a.pos = before; a.speed = 0.f; a.timer = 0.f; }             // and an elephant goes in no deeper than its ankles
            playLocomotion(a, clip, std::max(a.speed, sp * .25f));
            float d = glm::distance(a.pos, a.target);
            if (d < 2.5f || a.timer <= 0) {
                if (s.family == Family::Wader) setBehaviour(a, Behaviour::Idle, a.rng.range(4.f, 12.f));
                else if (s.family == Family::Deer && w.groundHeight(a.pos) < 2.6f) { a.yaw = a.yaw; setBehaviour(a, Behaviour::Drink, a.rng.range(6.f, 10.f)); }
                else if (toWater && w.groundHeight(a.pos) < .6f) setBehaviour(a, Behaviour::Drink, a.rng.range(9.f, 15.f));
                else chooseGroundNext();
            }
            break;
        }
        case Behaviour::Flee: {
            // Run directly away; the steering feeler bends the path around trees, steep ground and water.
            vec2 away = -toDir;
            if (reactive && prof.zigzagAmp > 0.f) {   // the hare swerves as it runs
                float ang = prof.zigzagAmp * std::sin(a.fleeT * 6.2831853f * prof.zigzagHz);
                float c = std::cos(ang), sn = std::sin(ang);
                away = vec2(away.x * c - away.y * sn, away.x * sn + away.y * c);
            }
            a.fleeT += dt;
            vec2 goal = world::Reserve::clamp(a.pos + away * 40.f, world::kAnimalInset + 6.f);   // at the edge they run along it
            if (a.leader >= 0) {
                vec2 lf(std::sin(animals_[a.leader].yaw), std::cos(animals_[a.leader].yaw));
                goal = animals_[a.leader].pos + a.followOffset * .6f + lf * 8.f;
            }
            float top = reactive && prof.fleeSpeed > 0.f ? prof.fleeSpeed : s.runSpeed;
            moveToward(a, goal, top, dt, true, reactive ? prof.fleeAccel : 0.f, reactive ? prof.fleeTurnRate : 0.f);
            playLocomotion(a, s.cRun, std::max(a.speed, top * .5f));
            if (reactive ? a.brain.mode != BrainMode::Fleeing : now != Awareness::Flee) {
                a.home = a.pos;
                setBehaviour(a, Behaviour::Alert, 3.f);
            }
            break;
        }
        case Behaviour::Strike:
            a.speed = 0;
            if (a.timer <= 0) setBehaviour(a, Behaviour::Idle, a.rng.range(5.f, 12.f));
            break;
        case Behaviour::Float:
            a.speed = 0;
            if (a.timer <= 0 && a.leader >= 0 && s.profile->flockAlarm) {
                // A flock follower keeps with the flock: it drifts back to its place beside the leader, otherwise it dabbles or rests.
                vec2 place = animals_[a.leader].pos + a.followOffset;
                if (glm::distance(a.pos, place) > 6.f && w.groundHeight(place) < -.3f) { a.target = place; setBehaviour(a, Behaviour::Swim, 14.f); }
                else if (a.rng.uniform() < .35f) setBehaviour(a, Behaviour::Dabble, s.rig.model->clips[s.cDabble].duration);
                else a.timer = a.rng.range(3.f, 8.f);
            } else if (a.timer <= 0) {
                float r = a.rng.uniform();
                if (r < .35f) setBehaviour(a, Behaviour::Dabble, s.rig.model->clips[s.cDabble].duration);
                else if (r < .75f) {
                    vec2 q = a.pos + vec2(a.rng.range(-18.f, 18.f), a.rng.range(-18.f, 18.f));
                    if (w.groundHeight(q) < -.3f) { a.target = q; setBehaviour(a, Behaviour::Swim, 14.f); }
                    else a.timer = 3.f;
                } else a.timer = a.rng.range(3.f, 8.f);
            }
            break;
        case Behaviour::Dabble:
            a.speed = 0;
            if (a.timer <= 0) setBehaviour(a, Behaviour::Float, a.rng.range(3.f, 8.f));
            break;
        case Behaviour::Swim: {
            const bool alarmed = reactive && a.brain.mode == BrainMode::Withdrawing;
            const float sp = alarmed ? prof.withdrawSpeed : s.walkSpeed;
            const vec2 before = a.pos;
            if (a.leader >= 0 && s.profile->flockAlarm && !alarmed) a.target = animals_[a.leader].pos + a.followOffset;   // keep station beside the leader
            moveToward(a, a.target, sp, dt, false);
            // Ducks stay on the water: a step that would take one onto the bank is undone and the swim ends.
            if (w.groundHeight(a.pos) > -.15f && w.groundHeight(before) <= -.15f) { a.pos = before; a.speed = 0.f; a.timer = 0.f; }
            if (reactive) playLocomotion(a, s.cSwim, std::max(a.speed, sp * .25f));   // paddle in step with the speed
            else a.anim.play(s.cSwim, .3f, 1.f);
            if (glm::distance(a.pos, a.target) < 1.f || a.timer <= 0) setBehaviour(a, Behaviour::Float, a.rng.range(3.f, 8.f));
            break;
        }
        case Behaviour::TakeOff:
            a.flightH += dt * 3.6f;
            a.speed = std::min(a.speed + dt * 4.f, 5.f);
            a.vel = vec2(std::sin(a.yaw), std::cos(a.yaw)) * a.speed;
            a.pos += a.vel * dt;
            a.yaw += std::clamp(std::remainder(std::atan2(a.target.x - a.pos.x, a.target.y - a.pos.y) - a.yaw, 6.2831853f), -1.6f * dt, 1.6f * dt);
            if (a.timer <= 0) setBehaviour(a, Behaviour::Fly, 40.f);
            break;
        case Behaviour::Fly: {
            vec2 d = a.target - a.pos;
            float l = glm::length(d);
            a.yaw += std::clamp(std::remainder(std::atan2(d.x, d.y) - a.yaw, 6.2831853f), -1.2f * dt, 1.2f * dt);
            a.speed = glm::mix(a.speed, 9.f, dt);
            a.vel = vec2(std::sin(a.yaw), std::cos(a.yaw)) * a.speed;
            a.pos += a.vel * dt;
            a.flightH = glm::mix(a.flightH, std::min(l * .35f, 18.f), dt * .6f);
            if (l < 12.f || a.timer <= 0) setBehaviour(a, Behaviour::Land, 20.f);
            break;
        }
        case Behaviour::Land: {
            a.speed = std::max(1.2f, a.speed - dt * 2.5f);
            a.vel = vec2(std::sin(a.yaw), std::cos(a.yaw)) * a.speed;
            a.pos += a.vel * dt;
            a.flightH = std::max(0.f, a.flightH - dt * 3.f);
            if (a.flightH <= 0.f || a.timer <= 0) {
                a.flightH = 0;
                a.speed = 0;
                if (reactive && s.family != Family::Duck) a.pos = w.pushOut(a.pos, s.bodyRadius);   // never come down inside a tree or rock
                a.home = a.pos;
                a.dist.level = .1f;
                a.dist.awareness = Awareness::Calm;
                if (a.leader < 0) a.flightGoalSet = false;   // a flock's flight is over once its leader is down
                if (s.family == Family::Duck) setBehaviour(a, Behaviour::Float, 4.f);
                else setBehaviour(a, Behaviour::Idle, a.rng.range(5.f, 10.f));
            }
            break;
        }
    }
    // Birds that flew must set down somewhere sensible: ducks on water, herons in shallows, grouse on land.
    if (a.behaviour == Behaviour::Land && !reactive) {
        float h = w.groundHeight(a.pos);
        if (s.family == Family::Duck && h > -.3f) { a.flightH = std::max(a.flightH, 1.f); a.timer = 3.f; a.target = world::lochCenter(); a.yaw += dt * .6f; }
        if (s.family == Family::Wader && h > .6f) { a.flightH = std::max(a.flightH, 1.f); a.timer = 3.f; a.yaw += dt * .4f; }
    }

    // Animals stay inside the reserve whatever they were doing (a flight or flee goal may point past the edge).
    a.pos = world::Reserve::clamp(a.pos, world::kAnimalInset);

    // --- ground contact ---
    float ground = w.groundHeight(a.pos);
    float targetY;
    if (s.family == Family::Duck) targetY = std::max(ground, world::kWaterLevel) + a.flightH;
    else targetY = ground + a.flightH;
    // The body follows the ground with a short lag (it hides the step in the terrain mesh). A running animal moves 8 m/s over slopes, and
    // 10 /s let it float up to 0.4 m above the ground downhill (found by the Sprint 3 per-frame check), so it follows faster then.
    a.y += (targetY - a.y) * std::min(1.f, dt * (a.flightH <= 0.f && a.speed > 3.f ? 30.f : 10.f));
    if (a.flightH <= 0.f && s.family != Family::Duck) {
        vec2 f(std::sin(a.yaw), std::cos(a.yaw)), r(f.y, -f.x);
        float L = s.bodyLength * .45f * a.scale, W = s.bodyRadius * .7f;
        float hF = w.groundHeight(a.pos + f * L), hB = w.groundHeight(a.pos - f * L);
        float hR = w.groundHeight(a.pos + r * W), hL = w.groundHeight(a.pos - r * W);
        float wantP = std::clamp(-std::atan2(hF - hB, 2.f * L), -.42f, .42f), wantR = std::clamp(std::atan2(hR - hL, 2.f * W) * .6f, -.22f, .22f);
        a.pitch += (wantP - a.pitch) * std::min(1.f, dt * 6.f);
        a.roll += (wantR - a.roll) * std::min(1.f, dt * 6.f);
    } else {
        a.pitch *= 1.f - std::min(1.f, dt * 4.f);
        a.roll *= 1.f - std::min(1.f, dt * 4.f);
    }
    a.anim.advance(s.rig, dt);
}

Wildlife::HeadGuess Wildlife::saveHeadGuess() const {
    HeadGuess g;
    for (auto& a : animals_) { g.head.push_back(a.headPos); g.valid.push_back(a.poseValid ? 1 : 0); }
    return g;
}
void Wildlife::restoreHeadGuess(const HeadGuess& g) {
    for (size_t i = 0; i < animals_.size() && i < g.head.size(); i++) { animals_[i].headPos = g.head[i]; animals_[i].poseValid = g.valid[i] != 0; }
}

void Wildlife::reset() {
    animals_.clear();
    draws_.clear();
    palette_.clear();
    spawnAll();   // seeded: identical to the initial state
}

void Wildlife::fixedUpdate(const PlayerInfo& p, float dt) {
    playerPos_ = p.pos;
    for (size_t i = 0; i < animals_.size(); i++) updateAnimal(animals_[i], int(i), p, dt);
}

void Wildlife::buildFrame(float extra, const vec3& cam, float lodScale) {
    draws_.clear();
    int joints = 0;
    for (auto& a : animals_) {
        Species& s = *a.sp;
        vec2 pos = a.pos + a.vel * extra;
        // Ground follows the visual position for mid-exposure samples, too.
        float yy = a.y;
        mat4 M = glm::translate(mat4(1.f), vec3(pos.x, yy + s.rig.groundOffset * a.scale, pos.y));
        M = glm::rotate(M, a.yaw, vec3(0, 1, 0));
        M = glm::rotate(M, a.pitch, vec3(1, 0, 0));
        M = glm::rotate(M, a.roll, vec3(0, 0, 1));
        M = glm::rotate(M, s.rig.modelYawOffset, vec3(0, 1, 0));
        M = glm::scale(M, vec3(a.scale));
        a.world = M;
        a.jointOffset = joints;
        vec3 headGuess = a.poseValid ? a.headPos : vec3(pos.x, yy + 1.f, pos.y);
        vec3 lookDir = glm::normalize(playerPos_ - headGuess + vec3(0, .001f, 0));
        PoseOut out;
        float d = glm::distance(vec3(pos.x, yy, pos.y), cam) / std::max(lodScale, 1.f);
        // Animation LOD: far animals still get every frame during capture, since `extra`-sampled shots need it.
        evaluatePose(s.rig, a.anim, extra, M, lookDir, a.lookWeight, palette_, joints, &out);
        if (debugBindPose) for (size_t ji = 0; ji < s.rig.model->joints.size(); ji++) palette_[joints + ji] = mat4(1.f);
        a.headPos = out.headPos;
        a.headFwd = out.headForward;
        a.poseValid = true;
        joints += int(s.rig.model->joints.size());
        render::AnimalDraw dr;
        dr.model = s.rig.model;
        dr.world = M;
        dr.jointOffset = a.jointOffset;
        dr.tint = a.tint;
        dr.lod = d > 150.f ? 2 : d > 40.f ? 1 : 0;
        dr.center = vec3(pos.x, yy + s.rig.model->center().y * a.scale, pos.y);
        dr.radius = s.rig.model->radius() * a.scale * 1.2f;
dr.id = a.id;
        dr.furLen = s.furLen * a.scale;
        dr.coat = s.coat;
        dr.noFurMask = s.noFurMask;
        if (d < 1500.f) draws_.push_back(dr);
    }
}

RayHit Wildlife::raycast(vec3 o, vec3 dir, float maxDist) const {
    RayHit best;
    for (auto& a : animals_) {
        vec3 center = vec3(a.pos.x, a.y + a.sp->rig.model->center().y * a.scale, a.pos.y);
        float rad = a.sp->bodyLength * .55f * a.scale;
        auto test = [&](vec3 c, float r) {
            vec3 oc = c - o;
            float t = glm::dot(oc, dir);
            if (t < 0 || t > maxDist) return;
            float d2 = glm::dot(oc, oc) - t * t;
            if (d2 < r * r && t < best.distance) { best.distance = t; best.animal = a.id; }
        };
        test(center, rad);
        test(a.headPos, std::max(.12f, a.sp->bodyRadius * .7f));
    }
    return best;
}

vec3 Wildlife::subjectPoint(int id) const {
    if (id < 1 || id > int(animals_.size())) return vec3(0);
    return animals_[id - 1].headPos;
}

Animal* Wildlife::nearest(vec3 p, const std::string& sid) {
    Animal* best = nullptr;
    float bd = 1e18f;
    for (auto& a : animals_) {
        if (!sid.empty() && a.sp->id != sid) continue;
        float d = glm::distance(vec3(a.pos.x, a.y, a.pos.y), p);
        if (d < bd) { bd = d; best = &a; }
    }
    return best;
}

uint64_t Wildlife::stateHash() const {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](float v) {
        uint32_t u;
        std::memcpy(&u, &v, 4);
        h = (h ^ u) * 1099511628211ULL;
    };
    for (auto& a : animals_) { mix(a.pos.x); mix(a.pos.y); mix(a.yaw); mix(float(a.behaviour)); }
    return h;
}

}  // namespace wl::wildlife
