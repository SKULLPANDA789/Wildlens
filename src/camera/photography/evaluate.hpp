// Photographic evaluation: transparent, explainable dimensions; no hidden multipliers.
#pragma once
#include <string>
#include <vector>

namespace wl::photo {

// Everything measured from the actual capture. Fractions are of the image frame.
struct PhotoMeasure {
    bool hasSubject = false;
    std::string species, behaviour;
    float visibleFrac = 0;     // subject pixels visible / frame pixels
    float occlusion = 0;       // fraction of the subject hidden by foreground
    float cx = .5f, cy = .5f;  // visible subject centroid (0..1)
    float headU = .5f, headV = .5f;
    bool headInFrame = false, headVisible = false;
    bool croppedByFrame = false;
    float facing = 0;          // +1 looking at camera, -1 facing away
    float cocSubjectMm = 0, cocLimitMm = 0.03f;
    float motionBlurFrac = 0;  // subject motion across exposure / frame height
    float shakeBlurFrac = 0;   // camera sway across exposure / frame height
    float subjectLuma = 0;     // display-referred mean of subject, 0..1
    float clipHigh = 0, clipLow = 0;   // fractions of whole-frame pixels clipped
    float subjectClipHigh = 0;
    float distanceM = 0;
    float disturbance = 0;     // 0 calm .. 1 fleeing because of the player
    bool subjectMoving = false;
    float momentValue = 0;     // 0 ordinary .. 1 distinctive action (from clip + species)
    float backgroundSeparation = 0;  // CoC of the background vs. limit, 0..1
    float habitatFrac = 0;     // fraction of frame that is environment, for "animal in habitat" reads
};

struct ScoreRow {
    std::string label;
    int score = 0;    // 0..100
    float weight = 1;
    std::string note;
};

struct Evaluation {
    std::vector<ScoreRow> rows;
    int overall = 0;
    int stars = 0;
    std::string headline;
};

Evaluation evaluatePhoto(const PhotoMeasure& m);

}  // namespace wl::photo
