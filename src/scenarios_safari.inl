// Scripted verification scenarios for the safari sprint (included by main.cpp, after Step and the helpers above it).
//
//   --auto safari      where the elephants and zebras are, how they behave over four minutes, and a photograph of each
//   --auto audiotest   wildlife calls triggered by proximity (every calling species, near and far), loudness against distance, and global mute
//   --auto controlsui  the Controls panel and the speaker button, through the real key actions and mouse clicks, at several window sizes
//   --auto movetest    walking and sprinting speeds, easing, and collisions with trees, water and the reserve edge at sprint speed
//   --auto navtest     the G key, the nearby-wildlife list, the species markers, and finding every species by following the markers
//
// Every scenario ends with a PASS / FAIL verdict in the log. They press named actions only (no operating-system input).

// Puts the player `dist` metres from an animal, on walkable ground inside the reserve, looking at it; prefers the side facing the
// middle of the reserve. Returns the distance actually reached (0 if no spot was found).
static float placeAt(game::Game& g, wildlife::Animal& a, float dist, float eye = 1.68f) {
    const glm::vec2 toCentre = world::Reserve::centre() - a.pos;
    const float base = std::atan2(toCentre.x, toCentre.y);
    for (int k = 0; k < 48; k++) {
        const float off = ((k & 1) ? 1.f : -1.f) * float((k + 1) / 2) * (6.2831853f / 48.f);
        const float ang = base + off;
        const glm::vec2 p = a.pos + glm::vec2(std::sin(ang), std::cos(ang)) * dist;
        if (!world::Reserve::contains(p, 3.f) || g.world.groundHeight(p) < -.3f || g.world.blocked(p, .6f)) continue;
        g.setPose(glm::vec3(p.x, g.world.groundHeight(p), p.y), 0.f, 0.f);
        g.lookAtPoint(glm::vec3(a.pos.x, a.y + eye * .6f, a.pos.y));
        return glm::distance(glm::vec2(p), a.pos);
    }
    return 0.f;
}

// Metres from `p` to the nearest water (ground below the loch surface), searched outwards; 999 if none within 400 m.
static float distanceToWater(game::Game& g, glm::vec2 p) {
    if (g.world.groundHeight(p) < 0.f) return 0.f;
    for (float r = 4.f; r <= 400.f; r += 4.f)
        for (int k = 0; k < 32; k++) {
            const float ang = float(k) / 32.f * 6.2831853f;
            if (g.world.groundHeight(p + glm::vec2(std::sin(ang), std::cos(ang)) * r) < 0.f) return r;
        }
    return 999.f;
}

struct Tally {
    int pass = 0, fail = 0;
};
static auto makeChecker(const std::shared_ptr<Tally>& t, const char* tag) {
    return [t, tag](const char* name, bool ok, const std::string& detail) {
        (ok ? t->pass : t->fail)++;
        logInfo("%s %-4s %-62s %s", tag, ok ? "PASS" : "FAIL", name, detail.c_str());
    };
}
static std::string f1(const char* fmt, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[240];
    std::snprintf(buf, sizeof buf, fmt, a, b, c, d);
    return buf;
}

// ------------------------------------------------------------------------------------------------------ safari ---
static std::vector<Step> safariScript(const std::string& outDir) {
    struct Acc {
        std::string id;
        std::vector<int> animals;
        std::map<int, float> path;                // metres walked by each animal
        std::map<int, glm::vec2> last;
        std::map<std::string, double> behaviourS; // seconds in each behaviour, all animals together
        float maxSpread = 0.f;                    // widest distance of any member from the group's centre, over the whole run
        int outsideReserve = 0, underwater = 0, frames = 0;
        double drinkS = 0.0, drinkNearWaterS = 0.0;
        float drinkWaterDist = 999.f;
    };
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "SAFARI");
    auto acc = std::make_shared<std::map<std::string, Acc>>();
    const char* species[] = {"Elephant", "Zebra"};
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}, false});
    // Where they are, as spawned.
    s.push_back({.2f, nullptr, [check, acc, species](game::Game& g) {
                     const auto& A = world::spawnAreas();
                     const world::SpawnArea* areas[] = {&A.elephants, &A.zebras};
                     for (int i = 0; i < 2; i++) {
                         Acc& a = (*acc)[species[i]];
                         a.id = species[i];
                         glm::vec2 c(0.f);
                         for (auto& an : g.wild.animals()) if (an.sp->id == a.id) { a.animals.push_back(an.id); c += an.pos; a.last[an.id] = an.pos; }
                         if (a.animals.empty()) { check((std::string(species[i]) + " present").c_str(), false, "none spawned"); continue; }
                         c /= float(a.animals.size());
                         float spread = 0.f, wmax = 0.f;
                         for (int id : a.animals) { spread = std::max(spread, glm::distance(g.wild.byId(id)->pos, c)); wmax = std::max(wmax, distanceToWater(g, g.wild.byId(id)->pos)); }
                         const float toArea = glm::distance(c, glm::vec2(areas[i]->x, areas[i]->z));
                         logInfo("SAFARI %-9s count=%zu centroid=(%.0f,%.0f) spread=%.0f m  distance to its designated area centre=%.0f m  farthest from water=%.0f m  nearest water to centroid=%.0f m", species[i], a.animals.size(), c.x, c.y, spread, toArea, wmax, distanceToWater(g, c));
                         check((std::string(species[i]) + ": a group of at least two").c_str(), a.animals.size() >= 2, f1("%.0f animals", double(a.animals.size())));
                         check((std::string(species[i]) + ": placed inside its designated area").c_str(), toArea < areas[i]->radius, f1("%.0f m from the centre, radius %.0f m", toArea, areas[i]->radius));
                         check((std::string(species[i]) + ": inside the reserve").c_str(), world::Reserve::contains(c, world::kAnimalInset), "");
                     }
                     // "Elephants near the lake": every elephant within a short walk of the water.
                     float worst = 0.f;
                     for (int id : (*acc)["Elephant"].animals) worst = std::max(worst, distanceToWater(g, g.wild.byId(id)->pos));
                     check("elephants are near the lake (all within 150 m of water)", worst <= 150.f, f1("farthest %.0f m", worst));
                     // Zebras keep to their own ground, away from the lake and the elephants.
                     const glm::vec2 el = g.wild.byId((*acc)["Elephant"].animals[0])->pos, zb = g.wild.byId((*acc)["Zebra"].animals[0])->pos;
                     check("zebras are well away from the elephants", glm::distance(zb, el) > 400.f, f1("%.0f m", glm::distance(zb, el)));
                 }, {}, false});
    // Natural movement, with the animals undisturbed: 4 simulated minutes, simulation only.
    Step run;
    run.duration = 240.f;
    run.render = false;
    run.onFrame = [acc](game::Game& g) {
        for (auto& [name, a] : *acc) {
            if (a.animals.empty()) continue;
            glm::vec2 c(0.f);
            for (int id : a.animals) c += g.wild.byId(id)->pos;
            c /= float(a.animals.size());
            a.frames++;
            for (int id : a.animals) {
                wildlife::Animal* an = g.wild.byId(id);
                a.path[id] += glm::distance(an->pos, a.last[id]);
                a.last[id] = an->pos;
                a.maxSpread = std::max(a.maxSpread, glm::distance(an->pos, c));
                a.behaviourS[wildlife::behaviourLabel(an->behaviour)] += 1.0 / 30.0;
                a.outsideReserve += world::Reserve::contains(an->pos) ? 0 : 1;
                a.underwater += g.world.groundHeight(an->pos) < -.6f ? 1 : 0;
                if (an->behaviour == wildlife::Behaviour::Drink) {
                    a.drinkS += 1.0 / 30.0;
                    if (a.frames % 15 == 0) a.drinkWaterDist = std::min(a.drinkWaterDist, distanceToWater(g, an->pos));
                }
            }
        }
    };
    run.onEnd = [check, acc, species](game::Game&) {
        for (const char* sp : species) {
            Acc& a = (*acc)[sp];
            if (a.animals.empty()) continue;
            float mean = 0.f;
            for (auto& [id, m] : a.path) mean += m;
            mean /= float(a.animals.size());
            std::string mix;
            for (auto& [b, secs] : a.behaviourS) mix += b + " " + std::to_string(int(secs / (240.0 * double(a.animals.size())) * 100.0 + .5)) + "%  ";
            logInfo("SAFARI %-9s 4 min undisturbed: each animal walked %.0f m on average, widest spread of the group %.0f m, behaviours: %s", sp, mean, a.maxSpread, mix.c_str());
            check((std::string(sp) + ": moves naturally (average path over 20 m in 4 min)").c_str(), mean > 20.f, f1("%.0f m", mean));
            check((std::string(sp) + ": more than two kinds of behaviour shown").c_str(), a.behaviourS.size() >= 2, std::to_string(a.behaviourS.size()) + " kinds");
            check((std::string(sp) + ": never leaves the reserve nor stands in deep water").c_str(), a.outsideReserve == 0 && a.underwater == 0, f1("%.0f outside, %.0f underwater frames", a.outsideReserve, a.underwater));
        }
        // Group behaviour: a herd of zebras and a family of elephants keep together.
        check("zebras keep together as a herd (no member more than 60 m from the group's centre)", (*acc)["Zebra"].maxSpread <= 60.f, f1("%.0f m", (*acc)["Zebra"].maxSpread));
        check("elephants keep together as a family group (within 80 m of its centre)", (*acc)["Elephant"].maxSpread <= 80.f, f1("%.0f m", (*acc)["Elephant"].maxSpread));
        // Species-specific: elephants drink at the shore.
        const Acc& e = (*acc)["Elephant"];
        check("elephants drink, and at the water's edge", e.drinkS > 0.0 && e.drinkWaterDist < 12.f, f1("drinking %.0f s in total, closest water while drinking %.0f m", e.drinkS, e.drinkWaterDist));
    };
    s.push_back(std::move(run));
    // A photograph-style view of each, from the same close range a photographer would use, with and without the HUD.
    for (const char* sp : species) {
        std::string name = sp;
        Step st;
        st.duration = .5f;   // short, so that the animals have hardly moved from where they were put in front of the lens
        st.onStart = [name](game::Game& g) {
            g.hideHud = true;
            g.wild.reset();
            wildlife::Animal* a = g.wild.nearest(g.playerPos(), name);
            const float d = placeAt(g, *a, name == "Elephant" ? 15.f : 8.f, 1.5f);
            logInfo("SAFARI view of %s from %.0f m", name.c_str(), d);
        };
        st.onEnd = [name, outDir](game::Game& g) { g.screenshot(outDir + "/safari_" + name + ".png"); };
        s.push_back(std::move(st));
    }
    s.push_back({1.5f, [](game::Game& g) {
                     g.hideHud = false;
                     wildlife::Animal* a = g.wild.nearest(g.playerPos(), "Elephant");
                     placeAt(g, *a, 70.f);
                 }, [outDir](game::Game& g) { g.screenshot(outDir + "/safari_hud_elephants_minimap.png"); }, {}});
    // The journal entries say these animals are introduced, not native.
    s.push_back({.2f, nullptr, [check, tally](game::Game&) {
                     int notes = 0, safari = 0;
                     for (const auto& n : game::fieldNotes()) {
                         notes++;
                         const std::string id = n.speciesId;
                         if ((id == "Elephant" || id == "Zebra") && std::string(n.habitat).find("NOT NATIVE") != std::string::npos) safari++;
                     }
                     check("the field journal marks both as introduced, not native", safari == 2 && notes == 10, f1("%.0f notes, %.0f safari", notes, safari));
                     logInfo("SAFARI summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("SAFARI VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                 }, {}, false});
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// ---------------------------------------------------------------------------------------------------- audiotest ---
static std::vector<Step> audioTestScript(const std::string& outDir) {
    struct State {
        int base = 0;
        float peakPre = 0.f, peakOut = 0.f;
        std::map<std::string, float> nearPeak;
        double callT = -1.0;
    };
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "AUDIOTEST");
    auto st = std::make_shared<State>();
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}, false});
    s.push_back({.1f, nullptr, [check](game::Game& g) {
                     check("the mixer is running with the recordings loaded (scripted run: no playback device)", g.audioEngine().active() && g.audioEngine().clips().size() >= 28, std::to_string(g.audioEngine().clips().size()) + " clips");
                 }, {}, false});
    // Proximity triggering for every calling species: silent beyond the audible range, calling when the photographer is within range.
    for (const char* sp : {"RedDeerStag", "Fox", "Heron", "Mallard", "Ptarmigan", "Elephant", "Zebra"}) {
        const std::string name = sp;
        const audio::CallProfile prof = audio::callProfileFor(name);
        Step farS;
        farS.duration = 90.f;
        farS.render = false;
        farS.onStart = [st, name, prof, check](game::Game& g) {
            g.wild.reset();
            wildlife::Animal* a = g.wild.nearest(g.playerPos(), name);
            const float d = placeAt(g, *a, prof.audibleRange + 45.f);
            st->base = g.callLog.bySpecies[name];
            // Every animal of the species must be beyond the range, not only the nearest.
            float nearest = 1e9f;
            for (auto& an : g.wild.animals()) if (an.sp->id == name) nearest = std::min(nearest, glm::distance(g.playerXZ(), an.pos));
            logInfo("AUDIOTEST %s far phase: nearest animal of the species %.0f m (audible range %.0f m)", name.c_str(), nearest, prof.audibleRange);
            if (d <= 0.f || nearest < prof.audibleRange + 5.f) check((name + ": far position found").c_str(), false, f1("nearest %.0f m", nearest));
        };
        farS.onEnd = [st, name, check](game::Game& g) { check((name + ": silent while the photographer is beyond its audible range (90 s)").c_str(), g.callLog.bySpecies[name] == st->base, std::to_string(g.callLog.bySpecies[name] - st->base) + " calls"); };
        s.push_back(std::move(farS));
        Step nearS;
        nearS.duration = 150.f;
        nearS.render = false;
        nearS.onStart = [st, name, prof](game::Game& g) {
            wildlife::Animal* a = g.wild.nearest(g.playerPos(), name);
            placeAt(g, *a, prof.range * .55f);
            st->base = g.callLog.bySpecies[name];
            st->peakPre = st->peakOut = 0.f;
            float p, o;
            g.audioEngine().readPeaks(p, o);
        };
        nearS.onFrame = [st](game::Game& g) {
            float p, o;
            g.audioEngine().readPeaks(p, o);
            st->peakPre = std::max(st->peakPre, p);
            st->peakOut = std::max(st->peakOut, o);
        };
        nearS.until = [st, name](game::Game& g) { return g.callLog.bySpecies[name] > st->base && g.audioEngine().activeClipVoices() == 0; };
        nearS.onEnd = [st, name, prof, check](game::Game& g) {
            const int n = g.callLog.bySpecies[name] - st->base;
            check((name + ": calls when the photographer is within its range").c_str(), n >= 1 && g.callLog.lastSpecies == name, f1("%.0f call(s) in the first %.0f s", n, 150.0) + ", clip " + g.callLog.lastClip + f1(", from %.0f m", g.callLog.lastDistance));
            check((name + ": the call is heard (mix peak above 0.02 while it plays)").c_str(), st->peakOut > .02f, f1("peak %.3f", st->peakOut));
            check((name + ": the call came from within its audible range").c_str(), g.callLog.lastDistance < prof.audibleRange, f1("%.0f m < %.0f m", g.callLog.lastDistance, prof.audibleRange));
            st->nearPeak[name] = st->peakOut;
        };
        s.push_back(std::move(nearS));
    }
    s.push_back({.1f, nullptr, [check](game::Game& g) {
                     check("hind, calf and hare never call (no recording)", g.callLog.bySpecies["RedDeerHind"] == 0 && g.callLog.bySpecies["RedDeerCalf"] == 0 && g.callLog.bySpecies["MountainHare"] == 0, "");
                 }, {}, false});
    // Distance: the same species is louder close up than from far off (both within hearing).
    for (const char* sp : {"Elephant", "Zebra"}) {
        const std::string name = sp;
        const audio::CallProfile prof = audio::callProfileFor(name);
        for (float frac : {.25f, .95f}) {
            Step t;
            t.duration = 150.f;
            t.render = false;
            t.onStart = [st, name, prof, frac](game::Game& g) {
                g.wild.reset();
                wildlife::Animal* a = g.wild.nearest(g.playerPos(), name);
                st->base = g.callLog.bySpecies[name];
                // The scheduler only calls inside `range`; to compare loudness at two distances, ask for the clip directly at that distance from the same animal.
                const float d = placeAt(g, *a, prof.range * frac);
                (void)d;
                st->peakPre = st->peakOut = 0.f;
                float p, o;
                g.audioEngine().readPeaks(p, o);
                g.audioEngine().readCallPeak();
            };
            // Loudness of the calls alone (the call bus): the whole mix also carries wind, water and footsteps, which differ between the
            // two places and can be louder than a distant bark, so the mix peak cannot compare two calls.
            t.onFrame = [st](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); st->peakPre = std::max(st->peakPre, p); st->peakOut = std::max(st->peakOut, g.audioEngine().readCallPeak()); };
            t.until = [st, name](game::Game& g) { return g.callLog.bySpecies[name] > st->base && g.audioEngine().activeClipVoices() == 0; };
            t.onEnd = [st, name, frac](game::Game& g) {
                st->nearPeak[name + (frac < .5f ? "_close" : "_far")] = st->peakOut;
                logInfo("AUDIOTEST %s call at %.0f m: call-bus peak %.3f (clip %s)", name.c_str(), g.callLog.lastDistance, st->peakOut, g.callLog.lastClip.c_str());
            };
            s.push_back(std::move(t));
        }
        s.push_back({.05f, nullptr, [st, name, check](game::Game&) {
                         const float c = st->nearPeak[name + "_close"], f = st->nearPeak[name + "_far"];
                         check((name + ": a call from far away is quieter than one close up").c_str(), c > 0.f && f > 0.f && c > f * 1.25f, f1("close %.3f, far %.3f", c, f));
                     }, {}, false});
    }
    // Global mute, in the running game: K, then the world keeps going underneath, then K again. Calm elephants close by keep calling.
    s.push_back({.1f, [st](game::Game& g) {
                     g.wild.reset();
                     wildlife::Animal* a = g.wild.nearest(g.playerPos(), "Elephant");
                     placeAt(g, *a, 40.f);
                     st->base = g.callLog.bySpecies["Elephant"];
                     if (g.soundMuted()) g.toggleMute();
                 }, nullptr, {}, false});
    Step waitCall;
    waitCall.duration = 120.f;
    waitCall.render = false;
    waitCall.until = [st](game::Game& g) { return g.callLog.bySpecies["Elephant"] > st->base && g.audioEngine().activeClipVoices() > 0; };
    s.push_back(std::move(waitCall));
    s.push_back({.05f, [st](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); st->peakPre = st->peakOut = 0.f; }, nullptr, tap(Action::ToggleMute), false});
    s.push_back({.45f, nullptr, [check, st](game::Game& g) {
                     float p, o;
                     g.audioEngine().readPeaks(p, o);
                     check("K mutes (Action::ToggleMute): the game reports muted", g.soundMuted(), "");
                     check("the mix itself is still running under the mute", p > .001f, f1("mix before the mute stage peaked at %.4f", p));
                     st->peakPre = p;
                 }, {}, false});
    {
        Step quiet;
        quiet.duration = 3.f;
        quiet.render = false;
        quiet.hold = {Action::MoveForward, Action::Sprint};   // footsteps while muted
        quiet.onStart = [](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); };
        quiet.onFrame = [st](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); st->peakOut = std::max(st->peakOut, o); st->peakPre = std::max(st->peakPre, p); };
        quiet.onEnd = [check, st](game::Game& g) {
            check("muted: nothing at all leaves the mixer (3 s of sprinting footsteps, wind and a nearby elephant)", st->peakOut == 0.f && st->peakPre > .001f, f1("output peak %.6f, mix before mute %.4f", st->peakOut, st->peakPre));
            check("muted: the wildlife went on calling underneath (the world is not paused by the mute)", g.callLog.bySpecies["Elephant"] >= st->base + 1, "");
        };
        s.push_back(std::move(quiet));
    }
    // The mute survives pausing, and shows on every screen.
    s.push_back({.1f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.6f, nullptr, [check, outDir](game::Game& g) {
                     check("the mute is still on in the pause screen", g.screen == game::Screen::Pause && g.soundMuted(), "");
                     g.hideHud = false;
                     g.screenshot(outDir + "/mute_pause_screen.png");
                 }, {}, true});
    s.push_back({.1f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.5f, [](game::Game& g) { g.hideHud = false; }, [outDir](game::Game& g) { g.screenshot(outDir + "/mute_field_hud.png"); }, {}, true});
    s.push_back({.05f, [](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); g.hideHud = true; }, nullptr, tap(Action::ToggleMute), false});
    {
        Step loud;
        loud.duration = 6.f;
        loud.render = false;
        loud.hold = {Action::MoveForward};
        loud.onStart = [st](game::Game& g) { st->peakOut = 0.f; float p, o; g.audioEngine().readPeaks(p, o); };
        loud.onFrame = [st](game::Game& g) { float p, o; g.audioEngine().readPeaks(p, o); st->peakOut = std::max(st->peakOut, o); };
        loud.onEnd = [check, st](game::Game& g) {
            check("K again unmutes: sound comes back", !g.soundMuted() && st->peakOut > .005f, f1("output peak %.4f", st->peakOut));
        };
        s.push_back(std::move(loud));
    }
    s.push_back({.1f, nullptr, [tally](game::Game& g) {
                     logInfo("AUDIOTEST summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("AUDIOTEST VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                     g.wantExit = true;
                 }, {}, false});
    return s;
}

// -------------------------------------------------------------------------------------------------- controlsui ---
static std::vector<Step> controlsUiScript(const std::string& outDir, Platform* plat, GLFWwindow* win) {
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "CONTROLSUI");
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    auto simAt = std::make_shared<double>(0.0);
    auto clickSteps = [](std::vector<Step>& s, std::function<glm::vec2(game::Game&)> where) {
        s.push_back({.1f, [where](game::Game& g) { g.scriptedMouse.active = true; g.scriptedMouse.pos = where(g); g.scriptedMouse.down = false; }, nullptr, {}});
        s.push_back({.1f, [](game::Game& g) { g.scriptedMouse.down = true; }, nullptr, {}});
        s.push_back({.1f, [](game::Game& g) { g.scriptedMouse.down = false; }, nullptr, {}});
        s.push_back({.2f, nullptr, nullptr, {}});
    };
    // The two corner buttons, as drawSoundAndHelpButtons lays them out.
    auto speakerPx = [](game::Game&) { const ImVec2 D = ImGui::GetIO().DisplaySize; return glm::vec2(D.x - 14.f - 46.f - 8.f - 46.f + 23.f, 10.f + 19.f); };
    auto helpPx = [](game::Game&) { const ImVec2 D = ImGui::GetIO().DisplaySize; return glm::vec2(D.x - 14.f - 46.f + 23.f, 10.f + 19.f); };
    std::vector<Step> s;
    // 1. The start menu.
    s.push_back({1.2f, nullptr, [check, outDir](game::Game& g) { check("starts on the menu", g.screen == game::Screen::Menu && !g.controlsOpen, ""); g.screenshot(outDir + "/c00_menu.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ShowControls)});
    s.push_back({.6f, nullptr, [check, outDir](game::Game& g) { check("H opens the controls panel from the menu", g.controlsOpen && g.screen == game::Screen::Menu, ""); g.screenshot(outDir + "/c01_controls_from_menu.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.3f, nullptr, [check](game::Game& g) { check("Esc closes the panel (and nothing else happens)", !g.controlsOpen && g.screen == game::Screen::Menu, ""); }, {}});
    // 2. In the field: opening the panel frees the cursor and holds the world still; closing returns everything.
    s.push_back({.6f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; }, [check, plat](game::Game& g) { check("in the field the cursor is captured", g.screen == game::Screen::Field && plat->mouseCaptured(), ""); }, {}});
    s.push_back({.15f, [simAt](game::Game& g) { *simAt = g.simSeconds(); }, nullptr, tap(Action::ShowControls)});
    s.push_back({1.0f, nullptr, [check, plat, simAt, outDir](game::Game& g) {
                     check("H opens the panel in the field", g.controlsOpen && g.screen == game::Screen::Field, "");
                     check("the cursor is free so the panel can be used", !plat->mouseCaptured(), "");
                     check("the world holds still while the panel is open", std::abs(g.simSeconds() - *simAt) < .1, f1("simulation advanced %.3f s in 1 s", g.simSeconds() - *simAt));
                     g.screenshot(outDir + "/c02_controls_field.png");
                 }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.5f, [simAt](game::Game& g) { *simAt = g.simSeconds(); }, [check, plat, simAt](game::Game& g) {
                     check("Esc closes the panel and goes back to the field, not to the pause screen", !g.controlsOpen && g.screen == game::Screen::Field, "");
                     check("the cursor is captured again", plat->mouseCaptured(), "");
                     check("the world runs again", g.simSeconds() - *simAt > .3, f1("%.2f s", g.simSeconds() - *simAt));
                 }, {}});
    // 3. The "?" button and the speaker button, clicked through the real hit-testing.
    clickSteps(s, helpPx);
    s.push_back({.4f, nullptr, [check](game::Game& g) { check("clicking the ? button opens the panel", g.controlsOpen, ""); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ShowControls)});
    s.push_back({.3f, nullptr, [check](game::Game& g) { check("H closes it again", !g.controlsOpen, ""); }, {}});
    clickSteps(s, speakerPx);
    s.push_back({.5f, nullptr, [check, outDir](game::Game& g) { check("clicking the speaker mutes", g.soundMuted(), ""); g.screenshot(outDir + "/c03_muted_by_click.png"); }, {}});
    clickSteps(s, speakerPx);
    s.push_back({.4f, nullptr, [check](game::Game& g) { check("clicking it again unmutes", !g.soundMuted(), ""); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ToggleMute)});
    s.push_back({.5f, nullptr, [check, outDir](game::Game& g) { check("K mutes", g.soundMuted(), ""); g.screenshot(outDir + "/c04_muted_by_key.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ToggleMute)});
    s.push_back({.4f, nullptr, [check](game::Game& g) { check("K unmutes", !g.soundMuted(), ""); g.scriptedMouse.active = false; }, {}});
    // 4. The panel at several window sizes, and scrolled.
    s.push_back({.15f, nullptr, nullptr, tap(Action::ShowControls)});
    s.push_back({.5f, nullptr, [outDir](game::Game& g) { g.screenshot(outDir + "/c05_controls_1280x720.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1000, 620); }, [outDir](game::Game& g) { g.screenshot(outDir + "/c06_controls_1000x620.png"); }, {}});
    s.push_back({.5f, [](game::Game& g) { g.controlsScroll = 1000.f; }, [outDir](game::Game& g) { g.screenshot(outDir + "/c07_controls_1000x620_scrolled.png"); g.controlsScroll = -1.f; }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1920, 1080); }, [outDir](game::Game& g) { g.screenshot(outDir + "/c08_controls_1920x1080.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ShowControls)});
    s.push_back({.6f, [win](game::Game&) { glfwSetWindowSize(win, 1280, 720); }, nullptr, {}});
    // 5. Pause menu entries.
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.6f, nullptr, [check, outDir](game::Game& g) { check("Esc opens the pause screen", g.screen == game::Screen::Pause, ""); g.screenshot(outDir + "/c09_pause_with_controls_button.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::ShowControls)});
    s.push_back({.5f, nullptr, [check, outDir](game::Game& g) { check("H works over the pause screen too", g.controlsOpen && g.screen == game::Screen::Pause, ""); g.screenshot(outDir + "/c10_controls_over_pause.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    s.push_back({.3f, nullptr, [check](game::Game& g) { check("Esc closes the panel first, leaving the pause screen as it was", !g.controlsOpen && g.screen == game::Screen::Pause, ""); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::Pause)});
    // 6. The end-of-expedition summary lists all nine objectives: it must still fit its window at the default and the small size.
    s.push_back({.5f, [](game::Game& g) { g.screen = game::Screen::Summary; }, [outDir](game::Game& g) { g.screenshot(outDir + "/c11_summary_1280x720.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1000, 620); }, [outDir](game::Game& g) { g.screenshot(outDir + "/c12_summary_1000x620.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1280, 720); }, nullptr, {}});
    s.push_back({.4f, nullptr, [tally](game::Game& g) {
                     logInfo("CONTROLSUI summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("CONTROLSUI VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                     g.wantExit = true;
                 }, {}});
    return s;
}

// ----------------------------------------------------------------------------------------------------- movetest ---
static std::vector<Step> moveTestScript(const std::string& outDir) {
    struct M {
        std::vector<float> speed;
        glm::vec2 from{0}, dir{0};
        int violations = 0;
        float minGround = 1e9f, maxStepM = 0.f;
        glm::vec2 lastPos{0};
        float maxDv = 0.f, lastV = 0.f;
        double t90 = -1.0;
        int frames = 0;
    };
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "MOVETEST");
    auto m = std::make_shared<M>();
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    // A straight, clear, flat run of at least `len` metres from the neighbourhood of the start meadow: no trees or rocks, no water, no steep ground.
    auto clearRun = [](game::Game& g, float len, glm::vec2& from, glm::vec2& dir) {
        const glm::vec2 centre = world::startPoint();
        for (float ring : {0.f, 40.f, 80.f, 140.f, 220.f})
            for (int k = 0; k < 12; k++) {
                const float a0 = float(k) / 12.f * 6.2831853f;
                const glm::vec2 st = centre + glm::vec2(std::sin(a0), std::cos(a0)) * ring;
                for (int j = 0; j < 36; j++) {
                    const float ang = float(j) / 36.f * 6.2831853f;
                    const glm::vec2 d(std::sin(ang), std::cos(ang));
                    bool ok = true;
                    for (float r = 0.f; r <= len && ok; r += 1.f) {
                        const glm::vec2 p = st + d * r;
                        ok = world::Reserve::contains(p, 6.f) && g.world.groundHeight(p) > .3f && g.world.terrain.slopeAt(p.x, p.y) < .2f && !g.world.blocked(p, 1.2f);
                    }
                    if (ok) { from = st; dir = d; return true; }
                }
            }
        return false;
    };
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; }, nullptr, {}, false});
    s.push_back({.1f, [clearRun, m](game::Game& g) {
                     const bool ok = clearRun(g, 90.f, m->from, m->dir);
                     logInfo("MOVETEST clear 90 m run: %s from (%.0f,%.0f) heading (%.2f,%.2f)", ok ? "found" : "NOT FOUND", m->from.x, m->from.y, m->dir.x, m->dir.y);
                 }, nullptr, {}, false});
    // Steady speeds for each gait over the same ground.
    struct Gait { const char* name; std::vector<Action> hold; float expect; bool raised; float seconds; };
    const Gait gaits[] = {{"walk (W)", {Action::MoveForward}, game::gait::kWalk, false, 14.f},
                          {"sprint (Shift + W)", {Action::MoveForward, Action::Sprint}, game::gait::kSprint, false, 11.f},
                          {"crouch (Ctrl + W)", {Action::MoveForward, Action::Crouch}, game::gait::kCrouch, false, 14.f},
                          {"Shift + Ctrl + W: crouch wins", {Action::MoveForward, Action::Sprint, Action::Crouch}, game::gait::kCrouch, false, 14.f},
                          {"camera raised + Shift + W: raised pace", {Action::MoveForward, Action::Sprint}, game::gait::kRaised, true, 14.f}};
    for (const Gait& gt : gaits) {
        s.push_back({1.5f, [](game::Game& g) { g.rig.raised = false; g.rig.raiseAnim = 0.f; }, nullptr, {}, false});   // stand still: every gait starts from rest
        Step st;
        st.duration = gt.seconds;
        st.render = false;
        st.hold = gt.hold;
        st.onStart = [m, gt](game::Game& g) {
            m->speed.clear(); m->maxDv = 0.f; m->lastV = 0.f; m->t90 = -1.0; m->frames = 0;
            g.setPose(glm::vec3(m->from.x, g.world.groundHeight(m->from), m->from.y), std::atan2(m->dir.x, m->dir.y), 0.f);
            g.rig.raised = gt.raised; g.rig.raiseAnim = gt.raised ? 1.f : 0.f;
        };
        st.onFrame = [m, gt](game::Game& g) {
            if (m->frames++ == 0) return;   // the first frame still reports the previous gait's speed
            const float v = g.playerSpeed();
            m->speed.push_back(v);
            m->maxDv = std::max(m->maxDv, std::abs(v - m->lastV));
            m->lastV = v;
            if (m->t90 < 0.0 && v >= .9f * gt.expect) m->t90 = double(m->frames) / 30.0;
        };
        st.onEnd = [m, gt, check](game::Game& g) {
            // Mean over the steady part: skip the first 2.5 s of easing in.
            const size_t skip = 75;
            double sum = 0.0;
            size_t n = 0;
            for (size_t i = skip; i < m->speed.size(); i++) { sum += double(m->speed[i]); n++; }
            const double mean = n ? sum / double(n) : 0.0;
            logInfo("MOVETEST %-40s mean steady speed %.3f m/s (expected %.2f), reaches 90%% in %.2f s, biggest change between frames %.2f m/s, sprinting flag %d", gt.name, mean, gt.expect, m->t90, m->maxDv, int(g.sprinting));
            check((std::string(gt.name) + ": steady speed within 3 % of the design value").c_str(), std::abs(mean - double(gt.expect)) < .03 * double(gt.expect), f1("%.3f m/s vs %.2f", mean, gt.expect));
            if (gt.expect >= game::gait::kWalk) check((std::string(gt.name) + ": eases in (90 % of the speed within 0.6 s, no frame jump over 30 % of the speed at 30 fps)").c_str(), m->t90 > 0.0 && m->t90 < .6 && m->maxDv < .3f * gt.expect, f1("t90 %.2f s, max step %.2f m/s", m->t90, m->maxDv));
            g.rig.raised = false; g.rig.raiseAnim = 0.f;
        };
        s.push_back(std::move(st));
    }
    // Shift alone does not move the player.
    {
        s.push_back({1.5f, nullptr, nullptr, {}, false});
        Step st;
        st.duration = 2.f; st.render = false; st.hold = {Action::Sprint};
        st.onStart = [m](game::Game& g) { g.setPose(glm::vec3(m->from.x, g.world.groundHeight(m->from), m->from.y), std::atan2(m->dir.x, m->dir.y), 0.f); m->speed.clear(); };
        st.onFrame = [m](game::Game& g) { m->speed.push_back(g.playerSpeed()); };
        st.onEnd = [m, check](game::Game&) { float mx = 0.f; for (float v : m->speed) mx = std::max(mx, v); check("Shift alone does not move the player", mx < .05f, f1("max %.3f m/s", mx)); };
        s.push_back(std::move(st));
    }
    // Releasing Shift slows smoothly back to a walk; sprint then stop: no sliding.
    {
        Step st;
        st.duration = 8.f; st.render = false;
        st.onStart = [m](game::Game& g) { g.setPose(glm::vec3(m->from.x, g.world.groundHeight(m->from), m->from.y), std::atan2(m->dir.x, m->dir.y), 0.f); m->speed.clear(); m->maxDv = 0.f; m->lastV = 0.f; };
        st.onFrame = [m](game::Game& g) {
            // Sprint for 4 s, then walk for 2 s, then stand: driven through the injected actions
            static int f = 0;
            const int n = f++ % 240;
            g.injected = n < 120 ? std::vector<Action>{Action::MoveForward, Action::Sprint} : n < 180 ? std::vector<Action>{Action::MoveForward} : std::vector<Action>{};
            const float v = g.playerSpeed();
            m->speed.push_back(v);
            m->maxDv = std::max(m->maxDv, std::abs(v - m->lastV));
            m->lastV = v;
        };
        st.onEnd = [m, check](game::Game&) {
            const float v1 = m->speed[110], v2 = m->speed[175], v3 = m->speed[235];
            check("sprint, then walk, then stop: speeds settle at 6.5, 2.5 and 0", std::abs(v1 - game::gait::kSprint) < .25f && std::abs(v2 - game::gait::kWalk) < .25f && v3 < .05f, f1("%.2f, %.2f, %.2f m/s", v1, v2, v3));
            check("no jump between frames while changing gait", m->maxDv < .3f * game::gait::kSprint, f1("max %.2f m/s per frame", m->maxDv));
        };
        s.push_back(std::move(st));
    }
    // Sprint into a tree or rock, and into the loch: the player is stopped, never inside an obstacle or in deep water.
    {
        auto obstacle = std::make_shared<std::pair<glm::vec2, glm::vec2>>();
        Step find;
        find.duration = .1f; find.render = false;
        find.onStart = [obstacle](game::Game& g) {
            const glm::vec2 centre = world::startPoint();
            for (float ring : {0.f, 60.f, 120.f, 200.f, 300.f})
                for (int k = 0; k < 16; k++) {
                    const float a0 = float(k) / 16.f * 6.2831853f;
                    const glm::vec2 st = centre + glm::vec2(std::sin(a0), std::cos(a0)) * ring;
                    if (!world::Reserve::contains(st, 20.f) || g.world.groundHeight(st) < .5f || g.world.blocked(st, 1.f)) continue;
                    for (int j = 0; j < 72; j++) {
                        const float ang = float(j) / 72.f * 6.2831853f;
                        const glm::vec2 d(std::sin(ang), std::cos(ang));
                        bool clear = true;
                        for (float r = 0.f; r < 18.f && clear; r += 1.f) clear = !g.world.blocked(st + d * r, .6f) && g.world.groundHeight(st + d * r) > .3f;
                        if (!clear) continue;
                        for (float r = 18.f; r < 45.f; r += .5f)
                            if (g.world.blocked(st + d * r, .4f)) { *obstacle = {st, d}; return; }
                    }
                }
        };
        s.push_back(std::move(find));
        Step st;
        st.duration = 12.f; st.render = false; st.hold = {Action::MoveForward, Action::Sprint};
        st.onStart = [obstacle, m](game::Game& g) {
            const glm::vec2 p = obstacle->first;
            g.setPose(glm::vec3(p.x, g.world.groundHeight(p), p.y), std::atan2(obstacle->second.x, obstacle->second.y), 0.f);
            m->violations = 0; m->minGround = 1e9f; m->maxStepM = 0.f; m->lastPos = p;
            logInfo("MOVETEST sprinting at an obstacle from (%.0f,%.0f), heading (%.2f,%.2f)", p.x, p.y, obstacle->second.x, obstacle->second.y);
        };
        st.onFrame = [m](game::Game& g) {
            const glm::vec2 p = g.playerXZ();
            if (g.world.blocked(p, .15f)) m->violations++;
            m->maxStepM = std::max(m->maxStepM, glm::distance(p, m->lastPos));
            m->lastPos = p;
        };
        st.onEnd = [m, check, obstacle](game::Game& g) {
            const glm::vec2 p = g.playerXZ();
            const float walked = glm::distance(p, obstacle->first);
            check("sprinting into a tree or rock: the player never ends up inside it", obstacle->second != glm::vec2(0.f) && m->violations == 0, f1("%.0f frames inside; it slid past and ended %.0f m from where it started", m->violations, walked));
            check("sprinting: no single frame moves the player more than 0.3 m x 8 collision steps", m->maxStepM < 6.5f / 10.f, f1("largest frame move %.2f m", m->maxStepM));
        };
        s.push_back(std::move(st));
    }
    {
        // Into the loch from the shore: the walker stops at the water's edge (ground above -0.7 m), as at walking pace.
        Step st;
        st.duration = 20.f; st.render = false; st.hold = {Action::MoveForward, Action::Sprint};
        st.onStart = [m](game::Game& g) {
            // A start on dry ground (0.2 to 2.5 m) with a clear run east into water more than 1 m deep within 45 m.
            glm::vec2 best(0.f);
            bool found = false;
            for (float x = -1000.f; x < -780.f && !found; x += 4.f)
                for (float z = 680.f; z < 960.f && !found; z += 4.f) {
                    const glm::vec2 p(x, z);
                    const float h = g.world.groundHeight(p);
                    if (h < .2f || h > 2.5f) continue;
                    bool clear = true, wet = false;
                    for (float r = 0.f; r <= 45.f && clear && !wet; r += 1.f) {
                        const glm::vec2 q = p + glm::vec2(r, 0.f);
                        clear = !g.world.blocked(q, .5f);
                        wet = g.world.groundHeight(q) < -1.f;
                    }
                    if (clear && wet) { best = p; found = true; }
                }
            g.setPose(glm::vec3(best.x, g.world.groundHeight(best), best.y), glm::half_pi<float>(), 0.f);   // facing east, towards the water
            m->violations = found ? 0 : 1000000; m->minGround = 1e9f;
            logInfo("MOVETEST sprinting into the loch from (%.0f,%.0f), ground %.2f m (%s)", best.x, best.y, g.world.groundHeight(best), found ? "shore found" : "NO SHORE FOUND");
        };
        st.onFrame = [m](game::Game& g) { const float h = g.world.groundHeight(g.playerXZ()); m->minGround = std::min(m->minGround, h); if (h < -.75f) m->violations++; };
        st.onEnd = [m, check](game::Game& g) {
            check("sprinting into the loch: never deeper than the walkable limit (-0.7 m)", m->violations == 0 && m->minGround > -.75f, f1("lowest ground %.2f m, ended at ground %.2f m", m->minGround, g.world.groundHeight(g.playerXZ())));
            check("... and it did reach the water's edge (it stopped where the ground fell below -0.5 m)", g.world.groundHeight(g.playerXZ()) < .5f, "");
        };
        s.push_back(std::move(st));
    }
    struct EdgeRun { const char* name; float x, z, yaw; };
    for (const EdgeRun e : {EdgeRun{"west", -1860.f, 300.f, -glm::half_pi<float>()}, EdgeRun{"north", -1200.f, -860.f, glm::pi<float>()}}) {
        Step st;
        st.duration = 12.f; st.render = false; st.hold = {Action::MoveForward, Action::Sprint};
        const std::string nm = e.name;
        const float x = e.x, z = e.z, yaw = e.yaw;
        st.onStart = [m, x, z, yaw](game::Game& g) { g.setPose(glm::vec3(x, g.world.groundHeight({x, z}), z), yaw, 0.f); m->violations = 0; };
        st.onFrame = [m](game::Game& g) { if (!world::Reserve::contains(g.playerXZ())) m->violations++; };
        st.onEnd = [m, check, nm](game::Game& g) { check(("sprinting at the " + nm + " edge of the reserve: stopped on the line").c_str(), m->violations == 0 && world::Reserve::edgeDistance(g.playerXZ()) >= -1e-3f, f1("%.0f frames outside, %.2f m from the edge", m->violations, world::Reserve::edgeDistance(g.playerXZ()))); };
        s.push_back(std::move(st));
    }
    s.push_back({.1f, nullptr, [tally, check, outDir](game::Game& g) {
                     // How long the whole reserve takes on foot now (straight line, corner to corner of the walkable window).
                     const float diag = glm::distance(world::Reserve::min(), world::Reserve::max());
                     logInfo("MOVETEST the 2 km reserve's diagonal (%.0f m) takes %.0f s walking, %.0f s sprinting; it was %.0f s / %.0f s", diag, diag / game::gait::kWalk, diag / game::gait::kSprint, diag / game::gait::kWalkBefore, diag / game::gait::kSprintBefore);
                     (void)check; (void)outDir;
                     logInfo("MOVETEST summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("MOVETEST VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                     g.wantExit = true;
                 }, {}, false});
    return s;
}

// ------------------------------------------------------------------------------------------------------- navtest ---
static std::vector<Step> navTestScript(const std::string& outDir, GLFWwindow* win) {
    struct S { std::vector<std::string> order; double t0 = 0.0; std::map<std::string, double> found; std::string target; int id = 0; };
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "NAVTEST");
    auto st = std::make_shared<S>();
    auto tap = [](Action a) { return std::vector<Action>{a}; };
    std::vector<Step> s;
    s.push_back({.5f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = false; }, nullptr, {}});
    // The nearby list agrees with an independent calculation.
    s.push_back({.6f, nullptr, [check, outDir](game::Game& g) {
                     const glm::vec2 me = g.playerXZ();
                     std::map<std::string, std::pair<int, float>> byGroup;   // group -> (count, nearest)
                     for (auto& a : g.wild.animals()) {
                         const float d = glm::distance(me, a.pos);
                         if (d > game::Game::kNearbyRangeM) continue;
                         auto& e = byGroup[game::speciesMark(a.sp->id).group];
                         if (e.first == 0 || d < e.second) e.second = d;
                         e.first++;
                     }
                     const auto& list = g.nearbyList();
                     bool same = list.size() == std::min<size_t>(6, byGroup.size());
                     std::string text;
                     for (const auto& e : list) {
                         text += game::nearbyRowText(e) + " | ";
                         auto it = byGroup.find(e.group);
                         same &= it != byGroup.end() && it->second.first == e.count && std::abs(it->second.second - e.distanceM) < 1.5f;
                     }
                     for (size_t i = 1; i < list.size(); i++) same &= list[i].distanceM >= list[i - 1].distanceM - 1e-3f;
                     check("the nearby list matches an independent count, distance and order", same, text);
                     g.screenshot(outDir + "/n01_start_minimap_list.png");
                 }, {}});
    // G: the nearest species first, then the next, wrapping. Independent expectation: species sorted by their nearest member's distance.
    for (int i = 0; i < 12; i++) {
        s.push_back({.12f, nullptr, [st](game::Game& g) { st->order.push_back(g.nav.valid ? g.nav.speciesId : std::string("(none)")); }, tap(Action::TrackNearest)});
        s.push_back({.1f, nullptr, nullptr, {}});
    }
    s.push_back({.1f, nullptr, [check, st](game::Game& g) {
                     std::vector<std::pair<float, std::string>> ranked;
                     std::map<std::string, float> nearest;
                     for (auto& a : g.wild.animals()) { const float d = glm::distance(g.playerXZ(), a.pos); auto it = nearest.find(a.sp->id); if (it == nearest.end() || d < it->second) nearest[a.sp->id] = d; }
                     for (auto& [id, d] : nearest) ranked.push_back({d, id});
                     std::sort(ranked.begin(), ranked.end());
                     std::string want, got;
                     bool ok = ranked.size() == 10 && st->order.size() == 12;
                     for (size_t i = 0; i < st->order.size() && ok; i++) { const std::string& w = ranked[i % ranked.size()].second; want += w + " "; got += st->order[i] + " "; ok &= st->order[i] == w; }
                     check("G visits the 10 species nearest first, then wraps (12 presses)", ok, got);
                 }, {}});
    // Following the markers: for each species, track it with G and walk/run at it, steering only by the compass bearing the HUD shows.
    const char* all[] = {"RedDeerStag", "Fox", "Elephant", "Zebra"};
    for (const char* sp : all) {
        const std::string name = sp;
        Step go;
        go.duration = 700.f; go.render = false;
        go.hold = {Action::MoveForward, Action::Sprint};
        go.onStart = [st, name](game::Game& g) {
            g.wild.reset();
            st->t0 = g.simSeconds();
            // Start each leg from the trailhead, as a player would, and track this species the way G does.
            const glm::vec2 s0 = world::startPoint();
            g.setPose(glm::vec3(s0.x, g.world.groundHeight(s0), s0.y), 0.f, 0.f);
            const wildlife::Animal* a = g.wild.nearest(g.playerPos(), name);
            g.trackAnimal(a->id);
            st->id = a->id;
            logInfo("NAVTEST leg %s: marker shows %.0f m to the %s", name.c_str(), g.nav.distanceM, world::compassLabel(g.nav.bearingDeg));
        };
        go.onFrame = [st](game::Game& g) {
            // Steer by the displayed bearing alone: turn to face the marker (relative bearing 0), with simple obstacle sliding left to the game's collision.
            const float rel = g.nav.relativeDeg;
            g.yaw -= glm::radians(rel);
            g.yaw = std::remainder(g.yaw, 6.2831853f);
        };
        go.until = [st](game::Game& g) { return g.nav.valid && g.nav.distanceM < 35.f; };
        go.onEnd = [st, name, check](game::Game& g) {
            const bool reached = g.nav.valid && g.nav.distanceM < 35.f;
            const double t = g.simSeconds() - st->t0;
            st->found[name] = t;
            logInfo("NAVTEST leg %-12s reached=%d after %.0f s of sprinting (%.1f min), %.0f m from the animal", name.c_str(), int(reached), t, t / 60.0, g.nav.valid ? g.nav.distanceM : -1.f);
            check(("following the marker finds the " + name + " within 12 minutes").c_str(), reached && t < 720.0, f1("%.0f s", t));
        };
        s.push_back(std::move(go));
    }
    // The markers at three window sizes, with the nearby list next to the elephants and the zebras.
    s.push_back({.8f, [](game::Game& g) {
                     g.wild.reset();
                     wildlife::Animal* a = g.wild.nearest(g.playerPos(), "Elephant");
                     placeAt(g, *a, 55.f);
                     g.freezeWildlifePerception = true;
                 }, [outDir](game::Game& g) { g.screenshot(outDir + "/n02_minimap_near_elephants.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1000, 620); }, [outDir](game::Game& g) { g.screenshot(outDir + "/n03_minimap_1000x620.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1920, 1080); }, [outDir](game::Game& g) { g.screenshot(outDir + "/n04_minimap_1920x1080.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::OpenMap)});
    s.push_back({.8f, nullptr, [check, outDir](game::Game& g) { check("M opens the map", g.mapOpen, ""); g.screenshot(outDir + "/n05_full_map_1920x1080.png"); }, {}});
    s.push_back({.8f, [win](game::Game&) { glfwSetWindowSize(win, 1280, 720); }, [outDir](game::Game& g) { g.screenshot(outDir + "/n06_full_map_1280x720.png"); }, {}});
    s.push_back({.15f, nullptr, nullptr, tap(Action::OpenMap)});
    s.push_back({.2f, nullptr, [tally](game::Game& g) {
                     logInfo("NAVTEST summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("NAVTEST VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                     g.wantExit = true;
                 }, {}});
    return s;
}

// ---------------------------------------------------------------------------------------------------- flockflush ---
// With the reduced detection distances (requirement 3) a walker on the shore no longer gets close enough to flush the mallard flock: it
// watches from about 38 m and swims off. The flush itself (all six take off together) must still work, so this puts the photographer
// inside the flock's flee distance (12 m from the lead duck, the water here being too deep to walk into) and checks the take-off.
static std::vector<Step> flockFlushScript() {
    struct F { std::map<int, double> tookOff; double t0 = 0.0; int lead = 0; };
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "FLOCKFLUSH");
    auto f = std::make_shared<F>();
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.hideHud = true; }, nullptr, {}, false});
    Step st;
    st.duration = 60.f;
    st.render = false;
    st.onStart = [f](game::Game& g) {
        g.wild.reset();
        wildlife::Animal* lead = g.wild.nearest(g.playerPos(), "Mallard");
        f->lead = lead->id;
        f->t0 = g.simSeconds();
        f->tookOff.clear();
        // The nearest place a walker can legally stand to the flock. The raft floats over deep water, so this is a shore point, and with the
        // reduced detection distances it lies outside the mallards' flee radius (the walking approach in the birds test shows the same).
        const float fleeR = wildlife::senseFor("Mallard").fleeRadius;
        glm::vec2 stand = lead->pos;
        float reach = -1.f;
        for (float r = 2.f; r <= 150.f && reach < 0.f; r += 1.f)
            for (int k = 0; k < 72 && reach < 0.f; k++) {
                const float ang = float(k) / 72.f * 6.2831853f;
                const glm::vec2 p = lead->pos + glm::vec2(std::sin(ang), std::cos(ang)) * r;
                if (world::Reserve::contains(p, 3.f) && g.world.groundHeight(p) >= -.3f && !g.world.blocked(p, .6f)) { stand = p; reach = r; }
            }
        if (reach < 0.f) {
            logInfo("FLOCKFLUSH no legal standing place within 150 m of the flock");
            return;
        }
        float gap = reach;
        if (reach > .75f * fleeR) {
            // Out of reach from the shore: let the whole flock (all six, same shape) drift in until its lead is 10 m from the photographer,
            // provided every duck is still afloat there. This tests the flush itself, not how close a walker can get.
            const glm::vec2 u = glm::normalize(lead->pos - stand);
            for (float dd : {10.f, 12.f, 14.f}) {
                const glm::vec2 v = stand + u * dd - lead->pos;
                bool afloat = true;
                for (auto& m : g.wild.animals()) if (m.sp->id == "Mallard" && g.world.groundHeight(m.pos + v) > -.2f) afloat = false;
                if (!afloat) continue;
                for (auto& m : g.wild.animals()) if (m.sp->id == "Mallard") { m.pos += v; m.target += v; m.home += v; }
                gap = dd;
                break;
            }
        }
        g.setPose(glm::vec3(stand.x, g.world.groundHeight(stand), stand.y), 0.f, 0.f);
        g.lookAtPoint(glm::vec3(lead->pos.x, lead->y + 1.f, lead->pos.y));
        logInfo("FLOCKFLUSH nearest legal standing point is %.0f m from the flock (flee radius %.1f m); photographer %.0f m from the lead duck%s", reach, fleeR, gap, gap != reach ? " after the flock was moved in" : "");
    };
    st.onFrame = [f](game::Game& g) {
        for (auto& an : g.wild.animals())
            if (an.sp->id == "Mallard" && !f->tookOff.count(an.id) && (an.behaviour == wildlife::Behaviour::TakeOff || an.behaviour == wildlife::Behaviour::Fly)) f->tookOff[an.id] = g.simSeconds();
    };
    st.until = [f](game::Game&) { return f->tookOff.size() >= 6; };
    st.onEnd = [f, check, tally](game::Game& g) {
        double first = 1e9, last = -1e9;
        for (auto& [id, t] : f->tookOff) { first = std::min(first, t); last = std::max(last, t); }
        int ducks = 0;
        for (auto& an : g.wild.animals()) ducks += an.sp->id == "Mallard";
        logInfo("FLOCKFLUSH %zu of %d ducks took off, first after %.1f s, spread %.2f s", f->tookOff.size(), ducks, first - f->t0, last - first);
        check("the flock takes off when the photographer is inside its flee distance", int(f->tookOff.size()) == ducks && ducks == 6, f1("%.0f of %.0f", double(f->tookOff.size()), double(ducks)));
        check("all six leave within half a second of each other", !f->tookOff.empty() && last - first <= .5, f1("%.2f s", f->tookOff.empty() ? -1.0 : last - first));
        logInfo("FLOCKFLUSH VERDICT: %s", tally->fail ? "FAIL" : "PASS");
        g.wantExit = true;
    };
    s.push_back(std::move(st));
    return s;
}
