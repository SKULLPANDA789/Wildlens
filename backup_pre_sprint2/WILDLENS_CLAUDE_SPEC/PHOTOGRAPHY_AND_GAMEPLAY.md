# WILDLENS — Camera, Photography, Traversal, and Gameplay

## 1. Camera is the central mechanic

The camera must be more than a zoom slider and shutter button. Build a comprehensible simulation of the controls that matter to wildlife photography. Use an original generic camera body and interface; do not reproduce Canon, Nikon, Sony, or other trademarks, logos, or exact protected product designs.

## 2. Lens model

Support a small, useful lens selection rather than a huge equipment catalogue. Candidate focal lengths include wide-angle, standard zoom, telephoto zoom, and long telephoto prime. Choose the actual set based on the first environment and photography challenges.

Focal length must affect field of view using sensor dimensions. Lens switching should change framing and perspective as expected. Model aperture as an f-number, not an arbitrary “blur” slider. Depth of field should respond to focal length, aperture, focus distance, and sensor assumptions. Explain any real-time approximations.

## 3. Exposure

Implement a coherent exposure model with:
- Shutter speed.
- Aperture.
- ISO.
- Exposure compensation or exposure-meter feedback.
- White balance.
- Highlight and shadow clipping feedback.

Shutter speed should influence motion blur or the ability to freeze motion. Aperture should influence depth of field and exposure. ISO should influence brightness and, if feasible, a restrained noise model. These controls must interact consistently; do not make each slider independently change image brightness in contradictory ways.

Use a documented sensor/exposure approximation. It need not be a full RAW pipeline, but the relationship between settings must be predictable and testable.

## 4. Focus and capture interaction

Support autofocus and manual focus at a practical level:
- Focus point or subject selection.
- Half-press to acquire focus.
- Full-press to capture.
- Focus confirmation or failure feedback.
- Optional subject tracking if stable and useful.
- Manual focus adjustment for deliberate close-up work.

The focus system should select a target depth and drive the simulated image's depth-of-field treatment. Do not claim sophisticated AI subject detection if the implementation is only a raycast against the nearest object.

## 5. Viewfinder and photo review

The camera view should provide useful information without obscuring the scene:
- Selected lens/focal length.
- Shutter, aperture, ISO, and exposure feedback.
- Focus state.
- Burst or single-shot mode if implemented.
- Battery/storage indicators only if they have gameplay meaning.

On capture, store a photo record with image or render target, timestamp, lens, settings, focus target, and relevant subject metadata. Provide a review screen or gallery. If screenshots are exported to disk, make the path and format clear and handle failure safely.

## 6. Photographic evaluation

Evaluate more than proximity. Possible dimensions:
- Subject focus/sharpness.
- Exposure and clipping.
- Composition and framing.
- Subject visibility and background separation.
- Behavioural moment/timing.
- Motion rendering appropriate to the intended shot.
- Species/context recognition.
- Ethical distance and disturbance.

Feedback should be interpretable. A photograph may be artistically valid without maximizing every metric. Avoid opaque scoring formulas and arbitrary bonuses.

## 7. Traversal and vehicles

Do not build a fleet. First determine whether the selected environment benefits from a vehicle and whether a suitable licensed model exists. If not, build a good on-foot experience.

If a vehicle is included, implement only the essentials required for credible traversal: acceleration, braking, steering, turning radius, ground contact, suspension response, wheel rotation, collision, and appropriate sound. Add a passenger/roof/window photography position only if it supports the core loop. Do not label arcade movement as realistic vehicle physics.

Possible transport concepts—open-sided safari vehicle, river boat, snow vehicle, desert 4x4, expedition boat—are environment-dependent options, not mandatory features.

## 8. Gameplay structure

A focused first expedition can provide:
- A clear location and objective.
- A small set of wildlife observations or photographic challenges.
- Equipment selection.
- Exploration and animal discovery.
- Camera operation and capture.
- Photo review and a concise expedition summary.

Free exploration or observation modes may follow once this loop works. Keep controls discoverable, support pause/restart, and make failure states understandable.

## 9. Supporting systems

A field guide or journal can show species facts, habitat, observation notes, and captured photographs. A map/compass or binocular view is useful only if it contributes to discovery and navigation. Keep UI functional and readable; do not spend more time on menus than on the core simulation.

## 10. Acceptance checks

Verify that:
- Changing focal length changes field of view correctly.
- Aperture changes depth of field and exposure consistently.
- Shutter speed affects motion capture in a predictable direction.
- ISO changes exposure and optional noise without breaking the image.
- Focus can be acquired, missed, and manually adjusted.
- Half-press and full-press are distinct.
- Captured photos preserve their settings and metadata.
- Review and scoring provide understandable feedback.
- Ethical distance affects feedback without making every close photograph automatically invalid.
