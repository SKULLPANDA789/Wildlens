# WILDLENS — Implementation Plan, Acceptance, and Verification

## 1. Execution strategy

Build a complete vertical slice before expanding content. The agent should make scope decisions from verified asset availability and prototype results, not from the maximum feature list.

### Gate 0 — Inspect
- Inspect repository, existing code, build system, assets, and project state.
- Detect OS, compiler, CMake, GPU, driver, OpenGL version, RAM, VRAM, and display resolution.
- Preserve existing work. Do not delete or overwrite files without a clear reason.
- Identify what already builds and what is broken.

### Gate 1 — Research and feasibility
- Research candidate environments and animal assets.
- Verify rights and technical suitability.
- Estimate integration work for models, rigs, animation, environment, audio, and vehicles.
- Select a small, coherent first scope.
- Record rejected options and reasons in the existing research file.

### Gate 2 — Technical proof
- Create the minimal OpenGL application and reproducible build.
- Load one representative environment asset and one animated animal.
- Verify camera controls, asset import, lighting, and performance.
- Do not proceed to large content acquisition until this proof works.

### Gate 3 — Complete vertical slice
Deliver one continuous experience: enter environment, find animal, observe/approach, operate camera, capture, review, and finish an expedition. Include only the environment, animals, weather/time, and traversal features that can be completed to a convincing standard.

### Gate 4 — Quality pass
Fix visible defects, animation problems, camera inconsistencies, loading issues, UI friction, and performance bottlenecks. Do not add new biomes during this gate.

### Gate 5 — Controlled expansion
Add a second environment or more species only if the vertical slice is stable and the new content has verified rights and adequate quality. Expand one major content dimension at a time.

### Gate 6 — Package
Create a clean build, verify startup and core loop, document controls and build/run steps, and provide a factual handoff.

## 2. Acceptance criteria

### Build and stability
- Clean configure and build using documented steps.
- Application starts without cloud credentials or runtime network access.
- No known crash in the core expedition loop.
- Window resize, pause, restart, and exit behave correctly.
- Missing assets and shader errors produce actionable messages.

### Visuals
- Selected environment has coherent scale, lighting, terrain, and vegetation.
- Animals have believable ground contact and no obvious persistent clipping.
- Shadowing, tone mapping, and material response are stable.
- No severe texture repetition, LOD popping, or major frame artefacts.
- Screenshots demonstrate the actual running application, not mock-ups.

### Wildlife
- Each included species passes its documented animation and behaviour checks.
- Player approach causes the intended simple response.
- Animals do not routinely pass through major obstacles or float above terrain.
- Behaviour is stable and reproducible under a fixed test seed.

### Photography
- Lens field of view is mathematically consistent with the selected sensor assumptions.
- Exposure controls interact coherently.
- Focus acquisition and capture work reliably.
- Photo review displays the actual captured result and settings.
- Evaluation feedback is understandable and does not reward harmful behaviour.

### Rights and assets
- Every shipped third-party asset has a verified rights record.
- Attribution is included where required.
- Unverified assets are excluded from the distributable build.
- No asset is represented as original or public domain without evidence.

## 3. Performance measurement

Measure; do not guess. Record:
- Hardware, driver, resolution, quality settings, and test scene.
- Average frame rate and frame-time percentiles where available.
- CPU and GPU frame time.
- Draw calls, visible instances, active animals, and shadow cost.
- Texture memory/VRAM estimates and loading time.
- Any stutter during asset loading or camera capture.

Use 1080p as a practical baseline on the known RTX 4050 6 GB reference system; test 1440p if feasible. A 60 FPS target is a useful goal, not a claim or a reason to cripple visual quality. Report actual measurements and the settings used. Provide scalable quality settings if performance varies.

## 4. Test strategy

Create automated tests for pure logic:
- Focal length to field-of-view conversion.
- Exposure-setting relationships and boundary handling.
- Deterministic random placement.
- Simulation state transitions.
- Photo metadata creation.
- Asset manifest validation and licence-status checks.

Create manual test scenarios for:
- Starting and completing an expedition.
- Finding and photographing each included animal.
- Focus, exposure, lens switching, and photo review.
- Animal response to approach and retreat.
- Time/weather transitions if implemented.
- Vehicle traversal if implemented.
- Window resizing, pause, restart, and shutdown.

## 5. Visual evidence

Capture genuine application screenshots at representative moments:
- Environment establishing shot.
- Wildlife at medium distance.
- Close-up animal detail.
- DSLR viewfinder with visible settings.
- Captured-photo review.
- Dawn/dusk or weather state if implemented.
- Vehicle only if included.

Keep evidence from the final build. Do not submit placeholder screenshots or edited images that conceal defects.

## 6. Risk register

Track only meaningful risks in this file:
- Asset licence unclear or incompatible.
- Model lacks rig/animation.
- Asset import pipeline incompatibility.
- Excessive vegetation or shadow cost.
- Camera optics too expensive or visually unstable.
- Scope expands before the vertical slice is complete.
- Cloud-agent/token or paid-asset budget is exhausted.
- Build depends on unavailable network resources.

For each risk, state likelihood, impact, mitigation, and whether it blocks release. Prioritize risks that threaten the core loop or legal distribution.

## 7. Token and cost discipline

The project must be developed with a finite cloud budget:
- Do not ask cloud agents to repeatedly restate the entire specification.
- Read the eight files once, then refer to relevant sections.
- Batch research and avoid redundant searches.
- Prefer local builds, tests, asset inspection, and profiling.
- Do not use paid APIs or cloud inference in the runtime.
- Avoid unnecessary multi-agent delegation and repeated context-heavy prompts.
- Stop research when there is enough evidence to decide.
- If a paid asset or service is essential, report its cost and seek approval before purchase.

## 8. Final handoff format

Provide a concise report containing:
1. What is implemented and verified.
2. What is implemented but not fully verified.
3. What remains a prototype or approximation.
4. What is deferred and why.
5. Selected assets and their licence/attribution status.
6. Build and run instructions.
7. Measured performance and test environment.
8. Known defects and next highest-value improvements.

Do not add a separate Markdown report file. Update this specification or provide the handoff in the final response. The finished project should be judged by the quality and completeness of its running vertical slice, not by the number of features or documentation files.


## 9. Status and risks (recorded 2026-11-08)

| Risk | Likelihood | Impact | Mitigation | Blocks release? |
|---|---|---|---|---|
| Red deer model provenance not itemised upstream | Known | Public release only | Marked `demo-only` in the manifest; confirm with the Terra authors or replace | Public: yes. Demo: no |
| Periodic frame-time spikes (p95 about 25 ms) | Observed | Mild unevenness | Cause not isolated; capture a per-pass trace | No |
| Stylised synthesised audio | Known | Immersion | Add licensed recordings after verifying rights | No |
| Source data needs network to rebuild | Low | Only when re-cooking | Cooked data lives in `assets/`, runtime is offline | No |

Evidence lives in `evidence/` (screenshots from the running application), `evidence/flow` (UI walk), `evidence/qa` (behaviour and skinning diagnostics), `evidence/photos` (captured frames).
