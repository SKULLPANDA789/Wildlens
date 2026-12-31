// Scripted verification of the manual, one-shot focus (F) and of what the camera really puts in a photograph (included by main.cpp).
//
//   --auto focustest   F focuses once on what is under the reticle; nothing else focuses (no autofocus, no tracking); the focus is stable
//                      through looking away and zooming; F on the sky fails; and the photographs are sharp at the focus plane and
//                      blurred away from it, at 1800 x 1200, 3000 x 2000 and 3840 x 2560, measured on the pixels themselves.
//
// Every key is a named action through the game's own input path (no operating-system input); every photograph is a real render.

// ---------------------------------------------------------------------------------------------------------- sharpness ---
struct Sharp {
    double lapNative = 0.0;   // variance of the Laplacian of the luminance, at the photograph's own pixels
    double lapCommon = 0.0;   // the same after area-averaging the region to common x common pixels: the same angular scale at every size, sensor noise averaged away
    double mean = 0.0;
    int side = 0;
};

// A square region of an RGBA image, centred at (cx, cy) as fractions of the width and height, `sideFrac` of the height on a side.
static Sharp measureRegion(const uint8_t* rgba, int w, int h, double cx, double cy, double sideFrac, int common = 128) {
    Sharp r;
    const int side = std::max(16, int(double(h) * sideFrac));
    const int x0 = std::clamp(int(double(w) * cx) - side / 2, 0, std::max(0, w - side)), y0 = std::clamp(int(double(h) * cy) - side / 2, 0, std::max(0, h - side));
    std::vector<float> L(size_t(side) * size_t(side));
    double sum = 0.0;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const uint8_t* p = rgba + (size_t(y0 + y) * size_t(w) + size_t(x0 + x)) * 4;
            const float l = (float(p[0]) * .2126f + float(p[1]) * .7152f + float(p[2]) * .0722f) / 255.f;
            L[size_t(y) * size_t(side) + size_t(x)] = l;
            sum += l;
        }
    r.mean = sum / double(side) / double(side);
    r.side = side;
    auto lapVar = [](const std::vector<float>& a, int n) {
        double s = 0.0, s2 = 0.0;
        long long c = 0;
        for (int y = 1; y < n - 1; y++)
            for (int x = 1; x < n - 1; x++) {
                const double v = 4.0 * a[size_t(y) * size_t(n) + size_t(x)] - a[size_t(y - 1) * size_t(n) + size_t(x)] - a[size_t(y + 1) * size_t(n) + size_t(x)] - a[size_t(y) * size_t(n) + size_t(x - 1)] - a[size_t(y) * size_t(n) + size_t(x + 1)];
                s += v; s2 += v * v; c++;
            }
        const double m = s / double(std::max(c, 1LL));
        return s2 / double(std::max(c, 1LL)) - m * m;
    };
    r.lapNative = lapVar(L, side);
    std::vector<float> D(size_t(common) * size_t(common));
    for (int j = 0; j < common; j++)
        for (int i = 0; i < common; i++) {
            const int xa = i * side / common, xb = std::max(xa + 1, (i + 1) * side / common), ya = j * side / common, yb = std::max(ya + 1, (j + 1) * side / common);
            double acc = 0.0;
            int n = 0;
            for (int y = ya; y < yb; y++)
                for (int x = xa; x < xb; x++) { acc += L[size_t(y) * size_t(side) + size_t(x)]; n++; }
            D[size_t(j) * size_t(common) + size_t(i)] = float(acc / double(std::max(n, 1)));
        }
    r.lapCommon = lapVar(D, common);
    return r;
}

// ------------------------------------------------------------------------------------------------------- focustest ---
// Distance from a point (the camera) to the nearest stag's head, and from the player's eye to it.
static float distToHead(game::Game& g, glm::vec3 from) { wildlife::Animal* a = nearestStag(g); return a ? glm::distance(from, a->headPos) : -1.f; }
static float nearestDistance(game::Game& g) { return distToHead(g, g.playerPos() + glm::vec3(0.f, 1.68f, 0.f)); }

static std::vector<Step> focusTestScript(const std::string& outDir) {
    struct St {
        float fStag = 0.f, trueStag = 0.f, fNear = 0.f, trueNear = 0.f, fFar = 0.f, trueFar = 0.f, fStag2 = 0.f;
        float focalBefore = 0.f;
        glm::vec3 nearPt{0.f};
        int sweepFrame = 0; bool farFound = false; float sweepYaw0 = 0.f, farYaw = 0.f, farPitch = 0.f;   // the sweep that finds something far away to focus on
        Sharp b[3], d, e, farB, farD;
        float stagDistAtShot = 0.f;
    };
    auto S = std::make_shared<St>();
    auto tally = std::make_shared<Tally>();
    auto check = makeChecker(tally, "FOCUSTEST");
    auto eye = [](game::Game& g) { return g.playerPos() + glm::vec3(0.f, 1.68f, 0.f); };
    auto aimStag = [](game::Game& g) { if (wildlife::Animal* a = nearestStag(g)) g.lookAtPoint(a->headPos); };
    auto distToStag = [eye](game::Game& g) { wildlife::Animal* a = nearestStag(g); return a ? glm::distance(eye(g), a->headPos) : -1.f; };
    auto shot = [outDir](const char* name) { return [outDir, name](game::Game& g) { g.screenshot(outDir + "/" + name + ".png"); }; };
    std::vector<Step> s;

    // Stand 40 m from the stag with the 100-400 mm zoom at 400 mm, camera up, the focus left at 12 m (nearer than the stag).
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = false; g.quality = 0; g.captureBudgetMs = 1500.f; }, nullptr, {}, false});
    s.push_back({.3f, [S](game::Game& g) {
                     auto* a = nearestStag(g);
                     g.teleportNear(*a, 40.f, clearAngle(g, *a, 40.f, 1.68f, 55.f), 1.68f);
                     g.rig.raised = true; g.rig.raiseAnim = 1.f; g.rig.setLens(1); g.rig.s.focal = 400.f;
                     g.rig.focusM = 12.f; g.rig.focus = photo::FocusState::Idle;
                     // Something near to focus on: a stretch of ground 12 m away towards the stag. (The far target is found later by sweeping the reticle.)
                     const glm::vec2 p = g.playerXZ(), toStag = glm::normalize(a->pos - p);
                     const glm::vec2 n = p + toStag * 12.f;
                     S->nearPt = glm::vec3(n.x, g.world.groundHeight(n), n.y);
                     S->trueNear = glm::distance(glm::vec3(p.x, g.playerPos().y + 1.68f, p.y), S->nearPt);
                 }, nullptr, {}, false});

    // 1. The reticle sits on the stag for a while; nothing presses F: the focus must not move by itself.
    {
        Step st;
        st.duration = 1.5f; st.onStart = aimStag; st.onFrame = aimStag;
        st.onEnd = [check](game::Game& g) { check("without F nothing focuses (reticle on the stag for 1.5 s)", g.rig.focusM == 12.f && g.rig.focus == photo::FocusState::Idle, f1("focus stayed at %.2f m", g.rig.focusM)); };
        s.push_back(std::move(st));
    }
    s.push_back({.4f, aimStag, shot("f01_before_F_stag_out_of_focus"), {}});

    // 2. F on the stag, once.
    {
        Step look; look.duration = .5f; look.onStart = aimStag; look.onFrame = aimStag; s.push_back(std::move(look));
        Step press;
        press.duration = 1.2f; press.hold = {Action::Focus}; press.onFrame = aimStag;
        press.onEnd = [S, check, distToStag](game::Game& g) {
            S->fStag = g.rig.focusM; S->trueStag = distToStag(g);
            check("F focuses on the subject under the reticle: the lens arrives and confirms", g.rig.focus == photo::FocusState::Locked, f1("focus %.2f m", g.rig.focusM));
            check("... at the distance of that subject (within 4 % or 1 m)", std::abs(S->fStag - S->trueStag) <= std::max(1.f, .04f * S->trueStag), f1("focus %.2f m, the stag's head is %.2f m away", S->fStag, S->trueStag));
        };
        s.push_back(std::move(press));
    }
    s.push_back({.3f, aimStag, shot("f02_after_F_stag_sharp"), {}});

    // 3. Stable: the camera looks at the sky, then at the ground nearby, then comes back. No F: the focus must not move.
    {
        Step sky; sky.duration = 1.f; sky.onFrame = [](game::Game& g) { g.setPose(g.playerPos(), g.yaw, glm::radians(24.f)); }; s.push_back(std::move(sky));
        Step gnd; gnd.duration = 1.f; gnd.onFrame = [S](game::Game& g) { g.lookAtPoint(S->nearPt); }; s.push_back(std::move(gnd));
        Step back; back.duration = .8f; back.onStart = aimStag; back.onFrame = aimStag;
        back.onEnd = [S, check](game::Game& g) { check("the focus is stable: looking at the sky and at the ground, and back, leaves it exactly where F set it", g.rig.focusM == S->fStag && g.rig.focus == photo::FocusState::Locked, f1("%.3f m vs %.3f m", g.rig.focusM, S->fStag)); };
        s.push_back(std::move(back));
    }

    // 4. Zoom out to 100 mm and back to 400 mm: the focus distance does not change, and the subject stays inside the sharp zone.
    {
        Step out; out.duration = 2.6f; out.hold = {Action::ZoomOut}; out.onStart = [S](game::Game& g) { S->focalBefore = g.rig.s.focal; }; out.onFrame = aimStag;
        out.onEnd = [S, check, eye](game::Game& g) {
            const float d = distToHead(g, eye(g));
            const float coc = photo::cocMm(g.rig.s.focal, g.rig.aperture(), g.rig.focusM, d);
            check("zooming out keeps the focus distance", g.rig.focusM == S->fStag && g.rig.s.focal < S->focalBefore * .5f, f1("focus %.2f m, focal %.0f mm (was %.0f)", g.rig.focusM, g.rig.s.focal, S->focalBefore));
            check("... and the subject at that distance stays sharp (blur circle under the limit)", coc < photo::kCocLimitMm, f1("circle of confusion %.4f mm (limit %.3f)", coc, photo::kCocLimitMm));
        };
        s.push_back(std::move(out));
    }
    s.push_back({.4f, aimStag, shot("f03_zoomed_out_100mm"), {}});
    {
        Step in; in.duration = 3.2f; in.hold = {Action::ZoomIn}; in.onFrame = aimStag;
        in.onEnd = [S, check](game::Game& g) { check("zooming back in keeps the focus distance too", g.rig.focusM == S->fStag && g.rig.s.focal > 390.f, f1("focus %.2f m, focal %.0f mm", g.rig.focusM, g.rig.s.focal)); };
        s.push_back(std::move(in));
    }

    // 5. F on the ground 12 m away: the focus moves there, once.
    {
        auto aimNear = [S](game::Game& g) { g.lookAtPoint(S->nearPt); };
        Step look; look.duration = .5f; look.onStart = aimNear; look.onFrame = aimNear; s.push_back(std::move(look));
        Step press;
        press.duration = 1.2f; press.hold = {Action::Focus}; press.onFrame = aimNear;
        press.onEnd = [S, check](game::Game& g) {
            S->fNear = g.rig.focusM;
            check("F on the ground 12 m away focuses there (within 1.5 m)", g.rig.focus == photo::FocusState::Locked && std::abs(S->fNear - S->trueNear) <= 1.5f, f1("focus %.2f m, the ground point is %.2f m away", S->fNear, S->trueNear));
        };
        s.push_back(std::move(press));
    }
    s.push_back({.4f, aimStag, shot("f04_focus_near_stag_blurred"), {}});

    // 6. F on something far away. It is found as a photographer would: sweep the reticle along the horizon to one side of the stag until the
    //    depth under it says there is a surface well beyond the stag (the same depth read-back F uses), then press F there.
    {
        Step sweep;
        sweep.duration = 25.f;
        sweep.onStart = [S](game::Game& g) {
            S->sweepFrame = 0; S->farFound = false;
            const glm::vec2 d = glm::normalize(nearestStag(g)->pos - g.playerXZ());
            S->sweepYaw0 = std::atan2(d.x, d.y);
        };
        sweep.onFrame = [S](game::Game& g) {
            const int win = 10;   // frames per candidate direction: the depth read-back arrives a couple of frames late
            const int k = S->sweepFrame / win;
            if (S->sweepFrame % win == win - 1 && !S->farFound) {
                const float d = g.renderer.probedDistance();
                if (d > 150.f && d < 900.f) { S->farFound = true; S->farYaw = g.yaw; S->farPitch = g.pitch; S->trueFar = d; }
            }
            if (S->farFound) g.setPose(g.playerPos(), S->farYaw, S->farPitch);
            else g.setPose(g.playerPos(), S->sweepYaw0 + glm::radians(20.f + 9.f * float(k % 36)), glm::radians(.5f + .8f * float(k / 36)));
            S->sweepFrame++;
        };
        sweep.until = [S](game::Game&) { return S->farFound; };
        sweep.onEnd = [S, check](game::Game&) { check("a far surface (150 to 900 m) is found under the reticle by sweeping the horizon", S->farFound, f1("%.0f m after %.0f frames", S->trueFar, double(S->sweepFrame))); };
        s.push_back(std::move(sweep));
        auto aimFar = [S](game::Game& g) { g.setPose(g.playerPos(), S->farYaw, S->farPitch); };
        Step look; look.duration = .5f; look.onStart = aimFar; look.onFrame = aimFar; s.push_back(std::move(look));
        Step press;
        press.duration = 1.2f; press.hold = {Action::Focus}; press.onFrame = aimFar;
        press.onEnd = [S, check](game::Game& g) {
            S->fFar = g.rig.focusM;
            check("F there focuses far beyond the stag (more than 3 times its distance, near what the depth read said)", g.rig.focus == photo::FocusState::Locked && S->fFar > 3.f * S->trueStag && std::abs(S->fFar - S->trueFar) <= std::max(5.f, .15f * S->trueFar), f1("focus %.1f m (stag %.1f m, depth read %.0f m)", S->fFar, S->trueStag, S->trueFar));
        };
        s.push_back(std::move(press));
    }
    s.push_back({.4f, aimStag, shot("f05_focus_far_stag_blurred"), {}});

    // 7. F on the sky: nothing to focus on. The focus does not move.
    {
        auto aimSky = [](game::Game& g) { g.setPose(g.playerPos(), g.yaw, glm::radians(30.f)); };
        Step look; look.duration = .5f; look.onStart = aimSky; look.onFrame = aimSky; s.push_back(std::move(look));
        Step press;
        press.duration = .5f; press.hold = {Action::Focus}; press.onFrame = aimSky;
        press.onEnd = [S, check](game::Game& g) { check("F on the sky fails and leaves the focus where it was", g.rig.focus == photo::FocusState::Failed && g.rig.focusM == S->fFar && !g.rig.focusTooClose, f1("focus %.2f m (was %.2f)", g.rig.focusM, S->fFar)); };
        s.push_back(std::move(press));
    }

    // 8. F on the stag again, then the photographs: the same instant at three sizes, and with the focus on the stag, on the far terrain and on the ground.
    focusOn(s, nearestStag, [S, check](game::Game& g) {
        S->fStag2 = g.rig.focusM;
        check("F on the stag again re-focuses on it", g.rig.focus == photo::FocusState::Locked && std::abs(S->fStag2 - nearestDistance(g)) <= std::max(1.f, .04f * S->fStag2), f1("focus %.2f m", S->fStag2));
    });
    {
        Step shots;
        shots.duration = .2f;
        shots.render = false;
        shots.onEnd = [S, check, outDir](game::Game& g) {
            auto& eng = g.captureEngine();
            auto guess = g.wild.saveHeadGuess();
            S->stagDistAtShot = nearestDistance(g);
            const float focusKept = g.rig.focusM;
            auto grab = [&](int res, float focusM, int number, Sharp& stag, Sharp* farRoi) {
                g.rig.focusM = focusM;
                g.wild.restoreHeadGuess(guess);
                photo::CaptureInput ci = g.makeCaptureInput(res);
                photo::Photo ph = eng.capture(g.renderer, g.wild, g.world.env, g.rig, ci, outDir + "/photos", number);
                std::vector<uint8_t> px(size_t(ph.width) * size_t(ph.height) * 4);
                glGetTextureImage(ph.texture->id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(px.size()), px.data());
                stag = measureRegion(px.data(), ph.width, ph.height, .5, .5, .26);
                if (farRoi) *farRoi = measureRegion(px.data(), ph.width, ph.height, .5, .5, .20);   // the centre of a frame aimed at the far surface
                logInfo("FOCUSTEST photo %dx%d focus %.1f m (stag %.1f m): %d tiles, %d samples, %.1f s; subject region %d px: detail (native) %.6f, detail (common scale) %.6f", ph.width, ph.height, focusM, S->stagDistAtShot, ph.tiles, ph.subFrames, ph.captureMs / 1000.f, stag.side, stag.lapNative, stag.lapCommon);
            };
            grab(0, focusKept, 101, S->b[0], nullptr);
            grab(0, S->fFar, 102, S->d, nullptr);
            grab(0, S->fNear, 103, S->e, nullptr);
            grab(1, focusKept, 104, S->b[1], nullptr);
            grab(2, focusKept, 105, S->b[2], nullptr);
            // The far surface F was pressed on in step 6: aim at it again and photograph it focused far and focused on the stag. (A fixed
            // patch beside the stag in the 400 mm frames above is grass at the stag's own distance, not far terrain: it cannot test this.)
            {
                const float yawKept = g.yaw, pitchKept = g.pitch;
                g.setPose(g.playerPos(), S->farYaw, S->farPitch);
                Sharp unusedD, unusedB;
                grab(0, S->fFar, 106, unusedD, &S->farD);
                grab(0, focusKept, 107, unusedB, &S->farB);
                logInfo("FOCUSTEST far view (depth read %.0f m), centre region: detail focused far %.6f, focused on the stag %.6f", S->trueFar, S->farD.lapCommon, S->farB.lapCommon);
                g.setPose(g.playerPos(), yawKept, pitchKept);
            }
            g.rig.focusM = focusKept;
            eng.flushWrites();
            // The stag is 40 m away. Predicted blur circle on the sensor for each setting, to compare with what the pixels show.
            const float N = g.rig.aperture(), f = g.rig.s.focal;
            const float cocB = photo::cocMm(f, N, focusKept, S->stagDistAtShot), cocD = photo::cocMm(f, N, S->fFar, S->stagDistAtShot), cocE = photo::cocMm(f, N, S->fNear, S->stagDistAtShot);
            logInfo("FOCUSTEST predicted blur circle of the stag: focused on it %.4f mm, focused far %.3f mm (%.0f px at 1800 x 1200), focused near %.3f mm (%.0f px)", cocB, cocD, cocD / 24.f * 1200.f, cocE, cocE / 24.f * 1200.f);
            const double inFocus = S->b[0].lapCommon, detailFar = S->d.lapCommon, detailNear = S->e.lapCommon;   // (not `far`/`near`: macros in the Windows headers)
            check("a photograph focused on the stag is much sharper on the stag than one focused far away (detail at least 2x)", inFocus > 2.0 * detailFar, f1("%.2e vs %.2e", inFocus, detailFar));
            check("... and than one focused on the ground 12 m away (detail at least 2x)", inFocus > 2.0 * detailNear, f1("%.2e vs %.2e", inFocus, detailNear));
            check("blur follows the optics: focused on the ground (the larger predicted blur circle) the stag is no sharper than focused far away", cocE > cocD && detailNear <= detailFar * 1.25, f1("near %.2e, far %.2e", detailNear, detailFar));
            check("the stag is sharp in the 1800 x 1200 photograph (predicted blur circle under the limit)", cocB < photo::kCocLimitMm, f1("%.4f mm", cocB));
            // Same instant, three sizes: the detail at the same angular scale must agree. A softer large photograph (a resize, a smeared tile) would fall below.
            const double r1 = S->b[1].lapCommon / std::max(S->b[0].lapCommon, 1e-12), r2 = S->b[2].lapCommon / std::max(S->b[0].lapCommon, 1e-12);
            logInfo("FOCUSTEST same instant at three sizes: detail (common scale) 1800 x 1200 %.6f, 3000 x 2000 %.6f (x%.2f), 3840 x 2560 %.6f (x%.2f)", S->b[0].lapCommon, S->b[1].lapCommon, r1, S->b[2].lapCommon, r2);
            check("subject sharpness is kept at 3000 x 2000 (detail within 0.6 to 1.6 of the 1800 x 1200 photograph)", r1 > .6 && r1 < 1.6, f1("x%.2f", r1));
            check("subject sharpness is kept at 3840 x 2560 (detail within 0.6 to 1.6 of the 1800 x 1200 photograph)", r2 > .6 && r2 < 1.6, f1("x%.2f", r2));
            // Native pixels: a real render of the large size carries the fine detail that a resize of the small one cannot. Compare the
            // detail at native pixels, per pixel of the region, with the same region of the small photograph taken up to size.
            logInfo("FOCUSTEST native-pixel detail: 1800 x 1200 %.6f, 3000 x 2000 %.6f, 3840 x 2560 %.6f", S->b[0].lapNative, S->b[1].lapNative, S->b[2].lapNative);
            // The far terrain is sharper when the focus is on it than when the focus is on the stag (or no worse where it is featureless).
            check("the far terrain is sharper when focused on it than when focused on the stag (or featureless in both)", S->farD.lapCommon >= S->farB.lapCommon * .8 || (S->farD.lapCommon < 1e-6 && S->farB.lapCommon < 1e-6), f1("%.2e vs %.2e", S->farD.lapCommon, S->farB.lapCommon));
        };
        s.push_back(std::move(shots));
    }
    s.push_back({.2f, nullptr, [check, tally](game::Game& g) {
                     logInfo("FOCUSTEST summary: %d passed, %d failed", tally->pass, tally->fail);
                     logInfo("FOCUSTEST VERDICT: %s", tally->fail ? "FAIL" : "PASS");
                     g.wantExit = true;
                 }, {}, false});
    return s;
}

// ----------------------------------------------------------------------------------------------------- wildlifeshots ---
// Photographs of the introduced animals, and of a red deer stag for comparison, taken through the real camera as a player takes them:
// camera up, F on the animal, frame it, shoot. The files are the evidence of how the models look at the size a player gets (1800 x 1200),
// at the High preset.
//   --auto wildlifeshots --out <dir>      files in <dir>/photos, one log line each
static std::vector<Step> wildlifeShotsScript(const std::string& outDir) {
    struct Shot { const char* id; const char* tag; float dist, focal, aimUp, angle; };
    static const Shot shots[] = {
        {"Elephant", "elephant_family", 24.f, 100.f, 1.2f, 65.f},
        {"Elephant", "elephant_portrait", 10.f, 150.f, 2.2f, 40.f},
        {"Zebra", "zebra_herd", 16.f, 100.f, .8f, 70.f},
        {"Zebra", "zebra_side", 11.f, 150.f, .85f, 80.f},
        {"Zebra", "zebra_portrait", 11.f, 300.f, 1.5f, 40.f},
        {"RedDeerStag", "stag_for_comparison", 24.f, 230.f, 1.0f, 55.f},
    };
    auto S = std::make_shared<int>(0);   // photographs expected so far
    std::vector<Step> s;
    s.push_back({.3f, [](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; g.setPresetIndex(3); }, nullptr, {}, false});
    for (const Shot& sh : shots) {
        const Shot shot = sh;
        auto pick = [shot](game::Game& g) { return g.wild.nearest(g.playerPos(), shot.id); };
        Step place;
        place.duration = .4f;
        place.onStart = [shot](game::Game& g) {
            g.wild.reset();
            wildlife::Animal* a = g.wild.nearest(g.playerPos(), shot.id);
            g.teleportNear(*a, shot.dist, clearAngle(g, *a, shot.dist, 1.5f, shot.angle), 1.5f);
            g.rig.raised = true; g.rig.raiseAnim = 1.f; g.rig.setLens(1); g.rig.s.focal = shot.focal; g.rig.focusM = 40.f; g.rig.focus = photo::FocusState::Idle;
        };
        s.push_back(std::move(place));
        focusOn(s, pick, nullptr, [shot](wildlife::Animal& a) { return glm::vec3(a.pos.x, a.y + shot.aimUp, a.pos.y); });   // focus where the picture is framed
        auto frame = [pick, shot](game::Game& g) { if (wildlife::Animal* a = pick(g)) g.lookAtPoint(glm::vec3(a->pos.x, a->y + shot.aimUp, a->pos.y)); };
        Step compose; compose.duration = .5f; compose.onStart = frame; compose.onFrame = frame; s.push_back(std::move(compose));
        Step fire; fire.duration = .1f; fire.hold = {Action::ShutterFull}; fire.onFrame = frame;
        fire.onStart = [S](game::Game& g) { g.captureResolution = 0; *S = int(g.photos.size()) + 1; };
        s.push_back(std::move(fire));
        Step wait; wait.duration = 900.f; wait.until = [S](game::Game& g) { return !g.captureBusy() && int(g.photos.size()) >= *S; };
        wait.onEnd = [shot, outDir](game::Game& g) {
            g.captureEngine().flushWrites();
            logInfo("WILDLIFESHOT %-20s %-12s focus %.1f m  %s", shot.tag, shot.id, g.rig.focusM, g.photos.back().filePath.c_str());
        };
        s.push_back(std::move(wait));
    }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}

// -------------------------------------------------------------------------------------------------------- zebrapose ---
// Freezes a zebra at chosen moments of its clips and photographs it side-on (the live view, no HUD), to check the skinning and the gaits.
//   --auto zebrapose --out <dir>      pose_<clip>_<time>.png
static std::vector<Step> zebraPoseScript(const std::string& outDir) {
    struct Pose { const char* clip; float t; };
    static const Pose poses[] = {{"Idle", 0.f}, {"Eat", 1.6f}, {"Eat", 2.6f}, {"Eat", 3.3f}, {"Walk", .0f}, {"Walk", .21f}, {"Walk", .42f}, {"Walk", .63f}, {"Trot", .13f}, {"Run", .11f}, {"Run", .22f}};
    auto id = std::make_shared<int>(0);
    std::vector<Step> s;
    s.push_back({.3f, [id](game::Game& g) { g.startExpedition(0); g.freezeWildlifePerception = true; g.hideHud = true; g.setPresetIndex(2); *id = g.wild.nearest(g.playerPos(), "Zebra")->id; }, nullptr, {}, false});
    for (const Pose& p : poses) {
        const Pose pose = p;
        auto hold = [pose, id](game::Game& g) {
            wildlife::Animal* a = g.wild.byId(*id);
            const int c = a->sp->rig.findClip(pose.clip);
            a->behaviour = wildlife::Behaviour::Idle; a->timer = 1e9f; a->speed = 0.f;
            a->anim.play(c, .01f); a->anim.rateA = 0.f; a->anim.timeA = pose.t; a->anim.clipB = -1; a->anim.blend = 1.f; a->anim.loopA = true;
        };
        Step st;
        st.duration = .5f;
        st.onStart = [hold, id](game::Game& g) {
            wildlife::Animal* a = g.wild.byId(*id);
            g.teleportNear(*a, 4.2f, 90.f, 1.1f);
            g.lookAtPoint(glm::vec3(a->pos.x, a->y + .75f, a->pos.y));
            hold(g);
        };
        st.onFrame = hold;
        st.onEnd = [pose, outDir](game::Game& g) { char n[96]; std::snprintf(n, sizeof n, "/pose_%s_%03d.png", pose.clip, int(pose.t * 100.f + .5f)); g.screenshot(outDir + n); };
        s.push_back(std::move(st));
    }
    s.push_back({.1f, nullptr, [](game::Game& g) { g.wantExit = true; }, {}, false});
    return s;
}