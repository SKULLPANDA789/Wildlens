#include "camera/photography/evaluate.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl::photo {
namespace {

int pct(float x) { return int(std::round(std::clamp(x, 0.f, 1.f) * 100.f)); }
float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
std::string fmt(const char* f, float a) {
    char b[160];
    std::snprintf(b, sizeof b, f, a);
    return b;
}

ScoreRow scoreFocus(const PhotoMeasure& m) {
    float ratio = m.cocSubjectMm / std::max(m.cocLimitMm, 1e-5f);
    ScoreRow r{"Focus", pct(1.f - smooth(0.8f, 4.f, ratio)), 3.f, ""};
    if (ratio < 1.f) r.note = "Subject is inside the depth of field: critically sharp.";
    else if (ratio < 2.5f) r.note = "Slightly soft: focus sits just off the subject. Half-press on the head and wait for the green confirm.";
    else r.note = fmt("Missed focus: blur on the subject is %.1fx the sharpness limit. Re-acquire, or stop down for more depth.", ratio);
    return r;
}

ScoreRow scoreExposure(const PhotoMeasure& m) {
    // Subject should sit in the mid-tones, without blown highlights or crushed shadows across the frame.
    float l = m.subjectLuma;
    float tone = 1.f - smooth(.10f, .28f, std::abs(l - .42f));
    float clip = 1.f - smooth(.01f, .12f, m.subjectClipHigh) * .6f - smooth(.04f, .35f, m.clipHigh) * .25f - smooth(.15f, .6f, m.clipLow) * .25f;
    ScoreRow r{"Exposure", pct(tone * clip), 2.f, ""};
    if (m.subjectClipHigh > .05f) r.note = "Highlights on the subject are clipped; no detail can be recovered there. Close down or lower ISO.";
    else if (l < .22f) r.note = "Subject is underexposed. Open up, slow the shutter or raise ISO.";
    else if (l > .62f) r.note = "Subject is overexposed. Stop down, shorten the shutter or lower ISO.";
    else if (m.clipHigh > .2f) r.note = "Subject is well exposed; the sky is blown out, an accepted trade-off for this light.";
    else r.note = "Subject sits comfortably in the mid-tones with detail held.";
    return r;
}

ScoreRow scoreComposition(const PhotoMeasure& m) {
    // Compare the head (or centroid) with the thirds grid; reward filling the frame without cropping.
    float u = m.headInFrame ? m.headU : m.cx, v = m.headInFrame ? m.headV : m.cy;
    float dThird = std::min({std::hypot(u - 1 / 3.f, v - 1 / 3.f), std::hypot(u - 2 / 3.f, v - 1 / 3.f), std::hypot(u - 1 / 3.f, v - 2 / 3.f), std::hypot(u - 2 / 3.f, v - 2 / 3.f)});
    float thirds = 1.f - smooth(.04f, .32f, dThird);
    float size = smooth(.012f, .09f, m.visibleFrac) * (1.f - smooth(.55f, .85f, m.visibleFrac) * .5f);
    float crop = m.croppedByFrame ? .72f : 1.f;
    float value = (.45f + .55f * thirds) * (.3f + .7f * size) * crop;
    ScoreRow r{"Composition", pct(value), 2.f, ""};
    if (m.visibleFrac < .012f) r.note = "Subject is very small in frame; move closer or use a longer lens, unless the landscape is the point.";
    else if (m.croppedByFrame && !m.headInFrame) r.note = "The frame cuts off the head. Reframe so the animal's face is included.";
    else if (m.croppedByFrame) r.note = "Tight crop clips part of the body. It can work, but leave room if the shape matters.";
    else if (dThird < .12f) r.note = "Head sits close to a thirds line, giving a balanced frame.";
    else r.note = "Subject is well sized. Try moving the head toward a thirds point for more tension.";
    return r;
}

ScoreRow scoreVisibility(const PhotoMeasure& m) {
    float vis = (1.f - smooth(.15f, .75f, m.occlusion)) * (m.headVisible ? 1.f : .55f);
    float facing = .75f + .25f * smooth(-.5f, .5f, m.facing);
    ScoreRow r{"Visibility", pct(vis * facing), 1.5f, ""};
    if (!m.headVisible) r.note = "The head is hidden, so identification is harder and the image loses its focal point.";
    else if (m.occlusion > .35f) r.note = "Vegetation blocks much of the animal. Shift sideways for a clean line of sight.";
    else if (m.facing < -.4f) r.note = "Animal is facing away. Patience may give you a better angle.";
    else r.note = "Clear line of sight to a recognisable subject.";
    return r;
}

ScoreRow scoreMoment(const PhotoMeasure& m) {
    ScoreRow r{"Moment", pct(.45f + .55f * m.momentValue), 1.f, ""};
    r.note = m.momentValue > .6f ? "A telling piece of behaviour: " + m.behaviour + "." : "Ordinary behaviour: " + m.behaviour + ". Watching longer could reveal a stronger moment.";
    return r;
}

ScoreRow scoreMotion(const PhotoMeasure& m) {
    float blurLimit = .004f;  // ~ 0.4% of frame height reads as "sharp" at normal viewing
    float subj = m.motionBlurFrac / blurLimit, shake = m.shakeBlurFrac / blurLimit;
    float tot = std::max(subj, shake);
    float v = 1.f - smooth(1.f, 8.f, tot);
    ScoreRow r{"Motion", pct(v), 1.5f, ""};
    if (shake > 1.5f && shake >= subj) r.note = "Camera shake is visible at this focal length. Use a faster shutter or crouch to brace.";
    else if (subj > 4.f) r.note = "Subject motion blur is strong. It may read as intentional panning, but a faster shutter would freeze it.";
    else if (subj > 1.2f) r.note = "Slight subject motion blur at this shutter speed.";
    else r.note = m.subjectMoving ? "Motion frozen cleanly by the shutter." : "Sharp: the shutter was fast enough for a still subject.";
    return r;
}

ScoreRow scoreEthics(const PhotoMeasure& m) {
    float v = 1.f - smooth(.3f, .95f, m.disturbance);
    ScoreRow r{"Field ethics", pct(v), 1.5f, ""};
    if (m.disturbance > .75f) r.note = "The animal was fleeing because of your approach. Give it space; that costs it energy and the picture.";
    else if (m.disturbance > .35f) r.note = "The animal noticed you and is alert. Hold still or back away to let it settle.";
    else r.note = fmt("Undisturbed subject at %.0f m. A close shot is fine when the animal stays relaxed.", m.distanceM);
    return r;
}

ScoreRow scoreContext(const PhotoMeasure& m) {
    float sep = m.backgroundSeparation, hab = smooth(.5f, .95f, m.habitatFrac);
    float v = std::max(sep, hab * .9f);
    ScoreRow r{"Background", pct(.35f + .65f * v), 1.f, ""};
    if (sep > .6f) r.note = "Background melts away; the subject stands clear of it.";
    else if (hab > .6f) r.note = "Wide framing places the animal in its habitat.";
    else r.note = "Busy background at this depth of field. Open the aperture, or change angle for a distant backdrop.";
    return r;
}

}  // namespace

Evaluation evaluatePhoto(const PhotoMeasure& m) {
    Evaluation e;
    if (!m.hasSubject || m.visibleFrac < .0006f) {
        e.rows.push_back({"Exposure", pct(1.f - smooth(.04f, .35f, m.clipHigh) * .5f - smooth(.15f, .6f, m.clipLow) * .5f), 1.f, "Histogram check for this landscape frame."});
        e.overall = e.rows[0].score;
        e.stars = 0;
        e.headline = "Landscape: no wildlife in frame. Kept in your roll, not counted toward field observations.";
        return e;
    }
    e.rows = {scoreFocus(m), scoreExposure(m), scoreComposition(m), scoreVisibility(m), scoreMotion(m), scoreMoment(m), scoreContext(m), scoreEthics(m)};
    float total = 0, weights = 0;
    for (auto& r : e.rows) { total += r.score * r.weight; weights += r.weight; }
    e.overall = int(std::round(total / weights));
    e.stars = e.overall >= 85 ? 5 : e.overall >= 72 ? 4 : e.overall >= 58 ? 3 : e.overall >= 42 ? 2 : 1;
    const ScoreRow* low = &e.rows[0];
    for (auto& r : e.rows) if (r.score * r.weight < low->score * low->weight) low = &r;
    e.headline = e.overall >= 85 ? "Portfolio-worthy frame of a " + m.species + "."
                 : "Biggest gain available: " + low->label + ". " + low->note;
    return e;
}

}  // namespace wl::photo
