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
    species_.reserve(8);
    auto add = [&](const char* id, const char* name, const char* latin, Family fam, float w, float t, float r, float len, float rad, SenseProfile s) -> bool {
        Species sp;
        sp.id = id; sp.name = name; sp.latin = latin; sp.family = fam;
        sp.walkSpeed = w; sp.trotSpeed = t; sp.runSpeed = r; sp.bodyLength = len; sp.bodyRadius = rad; sp.senses = s;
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
        for (size_t j = 0; j < model->joints.size() && j < 32; j++) {
            const std::string& jn = model->joints[j].name;
            if (jn.find("Antler") != std::string::npos || jn.find("Paw") != std::string::npos || jn.find("Foot") != std::string::npos) sp.noFurMask |= 1u << j;
        }
        species_.push_back(std::move(sp));
        return true;
    };
    // Sense distances are gameplay tuning, informed by general field guidance to keep long distances from deer.
    bool ok = true;
    ok &= add("RedDeerStag", "Red deer (stag)", "Cervus elaphus", Family::Deer, 1.45f, 3.2f, 8.5f, 1.9f, .55f, {125, 50, .05f, .35f});
    ok &= add("RedDeerHind", "Red deer (hind)", "Cervus elaphus", Family::Deer, 1.3f, 3.0f, 8.f, 1.5f, .42f, {135, 55, .05f, .35f});
    ok &= add("RedDeerCalf", "Red deer (calf)", "Cervus elaphus", Family::Deer, 1.15f, 2.7f, 7.f, 1.f, .3f, {95, 38, .06f, .35f});
    ok &= add("Fox", "Red fox", "Vulpes vulpes", Family::Fox, 1.05f, 2.5f, 6.2f, .8f, .22f, {70, 26, .07f, .5f});
    ok &= add("MountainHare", "Mountain hare", "Lepus timidus", Family::SmallMammal, .75f, 1.8f, 6.8f, .5f, .15f, {38, 14, .08f, .25f});
    ok &= add("Heron", "Grey heron", "Ardea cinerea", Family::Wader, .5f, .7f, 1.2f, .5f, .22f, {75, 30, .06f, .4f});
    ok &= add("Mallard", "Mallard", "Anas platyrhynchos", Family::Duck, .55f, .8f, 1.f, .4f, .16f, {40, 15, .08f, .35f});
    ok &= add("Ptarmigan", "Ptarmigan", "Lagopus muta", Family::GroundBird, .4f, .9f, 2.4f, .3f, .12f, {26, 9, .1f, .4f});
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
        float h = w.groundHeight(p);
        if (h >= hMin && h <= hMax && w.terrain.slopeAt(p.x, p.y) <= slopeMax && w.terrain.maskAt(p.x, p.y).r <= forestMax && !w.blocked(p, .6f)) return p;
    }
    return around;
}

void Wildlife::spawnAll() {
    Pcg32 rng(seed_ ^ 0xBEEF);
    auto& w = *world_;
    vec2 start = world::startPoint();
    vec2 loch = world::lochCenter();

    // Main herd: open ground between the start meadow and the loch, 200-300 m from the player's start.
    vec2 herd = findNear(w, rng, start + vec2(-160.f, -420.f), 320.f, 2.f, 200.f, .035f, .08f);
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

    // A bachelor stag on the far side of the loch.
    spawn("RedDeerStag", findNear(w, rng, start + vec2(-700.f, -900.f), 400.f, 2.f, 300.f, .05f, .1f));

    // Fox along the forest edge.
    spawn("Fox", findNear(w, rng, start + vec2(140.f, -160.f), 200.f, 2.f, 200.f, .08f));
    spawn("Fox", findNear(w, rng, loch + vec2(240.f, 420.f), 300.f, 2.f, 260.f, .08f));

    // Hares on the moor.
    for (int i = 0; i < 4; i++) spawn("MountainHare", findNear(w, rng, start + vec2(rng.range(-380.f, 120.f), rng.range(-520.f, -120.f)), 120.f, 3.f, 260.f, .07f, .1f));

    // Herons in the shallows.
    for (vec2 c : {loch + vec2(-260.f, 110.f), loch + vec2(240.f, -180.f)}) {
        vec2 p = findNear(w, rng, c, 300.f, -.42f, -.08f, .25f);
        spawn("Heron", p);
    }
    // Mallards on open water near the eastern shore.
    vec2 raftCenter = findNear(w, rng, loch + vec2(-120.f, -20.f), 140.f, -3.f, -.5f, 1.f);
    for (int i = 0; i < 6; i++) spawn("Mallard", findNear(w, rng, raftCenter, 22.f, -5.f, -.3f, 1.f));

    // Ptarmigan high on the hillside.
    vec2 ptarm = findNear(w, rng, start + vec2(-300.f, -1500.f), 500.f, 200.f, 560.f, .34f);
    for (int i = 0; i < 4; i++) spawn("Ptarmigan", findNear(w, rng, ptarm, 14.f, 100.f, 600.f, .36f));
    logInfo("Spawned %zu animals", animals_.size());
}

void Wildlife::playLocomotion(Animal& a, int clip, float speed) {
    if (clip < 0) return;
    const auto& rig = a.sp->rig;
    float natural = rig.clipGroundSpeed[clip] * a.scale;
    float rate = natural > .05f ? std::clamp(speed / natural, .45f, 2.4f) : 1.f;
    a.anim.play(clip, .3f, rate);
}

void Wildlife::setBehaviour(Animal& a, Behaviour b, float duration) {
    a.behaviour = b;
    a.timer = duration;
    Species& s = *a.sp;
    switch (b) {
        case Behaviour::Idle: a.anim.play(s.cIdle, .4f, a.rng.range(.85f, 1.1f)); break;
        case Behaviour::Alert: a.anim.play(s.cIdle, .25f, .6f); break;
        case Behaviour::Graze: case Behaviour::Drink: a.anim.play(s.cEat >= 0 ? s.cEat : s.cIdle, .55f, a.rng.range(.85f, 1.1f)); break;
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
        bool woodsOk = a.sp->family != Family::Deer && a.sp->family != Family::SmallMammal;
        if (h > 1.f && world_->terrain.slopeAt(p.x, p.y) < .07f && (woodsOk || world_->terrain.maskAt(p.x, p.y).r < .3f)) return p;
    }
    return a.home;
}

void Wildlife::moveToward(Animal& a, vec2 goal, float speed, float dt, bool avoidWater) {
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
    float turnRate = 2.1f - std::min(speed, 8.f) * .12f;
    a.yaw += std::clamp(dy, -turnRate * dt, turnRate * dt);
    vec2 fwd(std::sin(a.yaw), std::cos(a.yaw));
    float align = std::clamp(glm::dot(fwd, dir), 0.15f, 1.f);
    float targetSpeed = speed * align;
    a.speed += std::clamp(targetSpeed - a.speed, -speed * 1.6f * dt, speed * 1.2f * dt);
    a.vel = fwd * a.speed;
    a.pos += a.vel * dt;
    a.pos = world_->pushOut(a.pos, a.sp->bodyRadius);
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
    Awareness before = a.dist.awareness;
    stepDisturbance(a.dist, s.senses, st, dt);
    Awareness now = a.dist.awareness;

    // Followers share their leader's flight: red deer herds move off together.
    if (a.leader >= 0 && animals_[a.leader].dist.awareness == Awareness::Flee && now != Awareness::Flee) {
        a.dist.awareness = now = Awareness::Flee;
        a.dist.level = std::max(a.dist.level, .86f);
        a.dist.fleeTimer = animals_[a.leader].dist.fleeTimer;
    }

    bool flying = a.sp->family == Family::Wader || a.sp->family == Family::Duck || a.sp->family == Family::GroundBird;
    if (now == Awareness::Flee && before != Awareness::Flee) {
        if (flying) {
            setBehaviour(a, Behaviour::TakeOff, 1.2f);
            // Birds relocate along the shore or further uphill.
            float ang = std::atan2(-toDir.x, -toDir.y) + a.rng.range(-.5f, .5f);
            vec2 awayV(std::sin(ang), std::cos(ang));
            a.target = a.pos + awayV * a.rng.range(90.f, 160.f);
        } else {
            setBehaviour(a, Behaviour::Flee, a.dist.fleeTimer);
        }
    } else if (now == Awareness::Alert && a.behaviour != Behaviour::Alert && a.behaviour != Behaviour::Flee && a.behaviour != Behaviour::Fly && a.behaviour != Behaviour::TakeOff && a.behaviour != Behaviour::Land) {
        setBehaviour(a, Behaviour::Alert, 2.f);
        a.speed = 0;
    }
    // Head turns toward the player while alert; a relaxed animal looks up occasionally.
    float wantLook = a.behaviour == Behaviour::Alert ? 1.f : 0.f;
    a.lookWeight += (wantLook - a.lookWeight) * std::min(1.f, dt * 3.f);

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
            } else if (r < .65f) setBehaviour(a, Behaviour::Graze, a.rng.range(5.f, 13.f));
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

    switch (a.behaviour) {
        case Behaviour::Idle: case Behaviour::Graze: case Behaviour::Peck: case Behaviour::Drink:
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
            }
            if (now == Awareness::Calm && a.timer <= 0) {
                if (s.family == Family::Duck) setBehaviour(a, Behaviour::Float, 2.f);
                else if (s.family == Family::Wader) setBehaviour(a, Behaviour::Idle, 4.f);
                else chooseGroundNext();
            }
            break;
        case Behaviour::Walk: case Behaviour::Trot: {
            float sp = a.behaviour == Behaviour::Trot ? s.trotSpeed : s.walkSpeed;
            int clip = a.behaviour == Behaviour::Trot && s.cTrot >= 0 ? s.cTrot : s.cWalk;
            if (a.leader >= 0 && a.behaviour != Behaviour::Alert) a.target = animals_[a.leader].pos + a.followOffset;
            bool wading = s.family == Family::Wader;
            moveToward(a, a.target, sp, dt, !wading);
            playLocomotion(a, clip, std::max(a.speed, sp * .25f));
            float d = glm::distance(a.pos, a.target);
            if (d < 2.5f || a.timer <= 0) {
                if (s.family == Family::Wader) setBehaviour(a, Behaviour::Idle, a.rng.range(4.f, 12.f));
                else if (s.family == Family::Deer && w.groundHeight(a.pos) < 2.6f) { a.yaw = a.yaw; setBehaviour(a, Behaviour::Drink, a.rng.range(6.f, 10.f)); }
                else chooseGroundNext();
            }
            break;
        }
        case Behaviour::Flee: {
            // Run directly away; the steering feeler bends the path around trees, steep ground and water.
            vec2 goal = a.pos - toDir * 40.f;
            if (a.leader >= 0) {
                vec2 lf(std::sin(animals_[a.leader].yaw), std::cos(animals_[a.leader].yaw));
                goal = animals_[a.leader].pos + a.followOffset * .6f + lf * 8.f;
            }
            moveToward(a, goal, s.runSpeed, dt, true);
            playLocomotion(a, s.cRun, std::max(a.speed, s.runSpeed * .5f));
            if (now != Awareness::Flee) {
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
            if (a.timer <= 0) {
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
            moveToward(a, a.target, s.walkSpeed, dt, false);
            a.anim.play(s.cSwim, .3f, 1.f);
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
                a.home = a.pos;
                a.dist.level = .1f;
                a.dist.awareness = Awareness::Calm;
                if (s.family == Family::Duck) setBehaviour(a, Behaviour::Float, 4.f);
                else setBehaviour(a, Behaviour::Idle, a.rng.range(5.f, 10.f));
            }
            break;
        }
    }
    // Birds that flew must set down somewhere sensible: ducks on water, herons in shallows, grouse on land.
    if (a.behaviour == Behaviour::Land) {
        float h = w.groundHeight(a.pos);
        if (s.family == Family::Duck && h > -.3f) { a.flightH = std::max(a.flightH, 1.f); a.timer = 3.f; a.target = world::lochCenter(); a.yaw += dt * .6f; }
        if (s.family == Family::Wader && h > .6f) { a.flightH = std::max(a.flightH, 1.f); a.timer = 3.f; a.yaw += dt * .4f; }
    }

    // --- ground contact ---
    float ground = w.groundHeight(a.pos);
    float targetY;
    if (s.family == Family::Duck) targetY = std::max(ground, world::kWaterLevel) + a.flightH;
    else targetY = ground + a.flightH;
    a.y += (targetY - a.y) * std::min(1.f, dt * 10.f);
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
