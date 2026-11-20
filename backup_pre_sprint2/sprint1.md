# WILDLENS — Sprint 1: Complete Project Audit and Implementation Status

Audit date: 2026-11-14. Repository: `D:\WILDLENS_OPTIMAL_CLAUDE_SPEC` (not a Git repository). This file is the single consolidated audit requested for Sprint 1; no source, asset, specification or build file was modified or deleted by the audit.

## Executive summary

**Does it build and run?** The pre-built `build/Release/wildlens.exe` and `wl_tests.exe` run on this machine. All 1,452 unit-test checks pass. Nine scripted application sessions exited cleanly with no crash entry. A source rebuild could **not** be attempted here: CMake and MSVC are not installed, and `build/` was generated for another path (`C:/Users/BHUVAN BAPAT/Downloads/...`).

**Verified and working:** one real-terrain biome (Glen Affric, Copernicus DEM + Sentinel-2), menu → field → camera → capture → review → journal → summary flow, resize/pause/restart/exit, the full camera maths (FOV, exposure, thin-lens DoF), thin-lens/time-sampled photographs, an eight-factor photo evaluation with an ethics row, deterministic simulation, and a red deer hind that grazes, becomes alert at ~57 m, flees at ~50 m and recovers to grazing.

**Partially implemented:** wildlife behaviour (one generic state machine; only the hind was verified), navigation (a compass tape only), the camera pipeline (optical zoom is real; capture is 1800 × 1200, not 4K), licensing (red deer are `demo-only` but loaded unconditionally).

**Missing:** any map, minimap, animal marker or objective guidance (REQ3); a compact reserve (REQ2: the player can walk a 5.9 km square, 93.8 % of it walkable, while all animals live in about 7 km²); genuine high-resolution capture; embedded photo metadata; equipment selection; eye rendering.

**Currently broken or anomalous:** in this audit's scripted runs on the Intel UHD GPU **no animal appeared in any of the six close-range screenshots that were inspected**, although frame 03 shows the same hillside and trees as the original evidence frame that has the stag at its centre; the cause was not isolated (s14, B1). The game also runs at about 5-7 fps at 1080p High on this machine (GPU median 138 ms; its own counter reads 10.1 fps because the frame time is clamped to 100 ms), and one photograph freezes the game for 15–35 s.

**Biggest problems:** (1) the user's hardware is an Intel iGPU, not the RTX 4050 the specs budget for; (2) finding animals is unguided; (3) the map is far larger than the content; (4) species differ only by numbers and a flee/fly switch; (5) the animals' 1024-px textures and 2–4k-triangle meshes cap what a high-resolution photograph can show.

**Recommended next sprint:** see s16: first fix the animal-visibility and harness reproducibility defects, then the compact reserve, navigation, and species behaviour profiles. High-resolution capture follows in Sprint 3.

## 1. Project Overview

WILDLENS is a Windows wildlife-photography simulator written in C++20 on OpenGL 4.5 Core (GLSL 4.50), CMake, GLFW, GLAD, GLM and Dear ImGui, with miniaudio for procedural sound and meshoptimizer/cgltf in an offline cooker. The code base is 6,997 lines of C++ in `src/` (43 files), 1,470 lines of GLSL (28 shaders), a 936-line asset cooker and a 169-line test file.

**What the application is today.** It starts on a menu over a view of the glen, where the player picks one of three time/weather presets (golden evening, misty dawn, overcast showers) and a quality level. "Enter the glen" places the player on foot at world position (-1152, 768) m in a single 6,144 m terrain built from the Copernicus GLO-30 DEM and a Sentinel-2 scene of Glen Affric. 26 animals of 8 model types are spawned deterministically. The player walks, crouches or sprints, raises a three-lens full-frame camera, half-presses to autofocus, shoots, reviews the frame with settings, histogram and an eight-row critique, works through six field objectives, reads a species journal and ends on a summary screen.

**State.** The rendering and camera mathematics are the strongest parts and are backed by tests. The weakest parts are guidance (no map), per-species behaviour depth, content scale (map size), capture resolution/speed, and asset licensing and detail. The project has no version control.

## 2. Audit Scope

### 2.1 Specification files (all read in full)

| # | File | Location | Inspected |
|---|---|---|---|
| 1 | CLAUDE.md | `WILDLENS_CLAUDE_SPEC/CLAUDE.md` (6,985 bytes) | Yes, completely |
| 2 | ENGINE_ARCHITECTURE.md | `WILDLENS_CLAUDE_SPEC/ENGINE_ARCHITECTURE.md` (8,138 bytes) | Yes, completely |
| 3 | GRAPHICS_AND_ENVIRONMENTS.md | `WILDLENS_CLAUDE_SPEC/GRAPHICS_AND_ENVIRONMENTS.md` (5,927 bytes) | Yes, completely |
| 4 | IMPLEMENTATION_AND_VERIFICATION.md | `WILDLENS_CLAUDE_SPEC/IMPLEMENTATION_AND_VERIFICATION.md` (8,272 bytes) | Yes, completely |
| 5 | PHOTOGRAPHY_AND_GAMEPLAY.md | `WILDLENS_CLAUDE_SPEC/PHOTOGRAPHY_AND_GAMEPLAY.md` (5,516 bytes) | Yes, completely |
| 6 | PROJECT_VISION.md | `WILDLENS_CLAUDE_SPEC/PROJECT_VISION.md` (6,288 bytes) | Yes, completely |
| 7 | RESEARCH_AND_ASSETS.md | `WILDLENS_CLAUDE_SPEC/RESEARCH_AND_ASSETS.md` (9,977 bytes) | Yes, completely |
| 8 | WILDLIFE_AND_ANIMATION.md | `WILDLENS_CLAUDE_SPEC/WILDLIFE_AND_ANIMATION.md` (5,143 bytes) | Yes, completely |

The eight files live in the subfolder `WILDLENS_CLAUDE_SPEC/`; there is no `CLAUDE.md` at the repository root. They are unchanged.

### 2.2 The six additional requirements (mandatory)

1. REQ1: keep only one best biome (Glen Affric).
2. REQ2: make the map small and well designed.
3. REQ3: implement an animal-location navigation system.
4. REQ4: believable, species-specific animal behaviour.
5. REQ5: significantly better camera zoom and photograph quality (ideally genuine 4K).
6. REQ6: reduce unnecessary project-folder size.

### 2.3 Method, evidence classes and limits

Evidence tags used in this document: **[T]** `wl_tests.exe` run in this audit; **[R]** executed in this audit (logs and images under `evidence/audit_s1/`); **[S]** screenshot viewed; **[C]** code inspection only; **[E]** pre-existing evidence artefact inspected but not reproduced. "Implemented and verified" is used where [T], [R] or [S] supports the claim, or, for structural and negative requirements (for example 'no engine framework', 'RAII wrappers'), where code inspection [C] is the appropriate test; those rows say so.

Limits that affect every status:

- **No toolchain.** `cmake`, `msbuild`, `cl`, `g++`, `clang++`, `ninja` and Visual Studio are absent. Configure/compile/link could not be re-run. The existing binaries were built on 2026-11-08 11:03 and are assumed to match the sources (source files are dated 11:02-11:04 the same day; not provable).
- **No human interactive play.** All application runs used the built-in `--auto` scripts, which press the same named actions as a player. The game window is not input-isolated: real mouse and keyboard events still reach it (s14, B2).
- **Different hardware.** Intel UHD Graphics, not the RTX 4050 in the specs. Frame times here are not comparable with `evidence/perf_1920x1080.txt`.
- **No downloads.** No asset, licence page or upstream repository was fetched, so licence statements rest on the project's own manifest.

### 2.4 What the audit changed

- Created `sprint1.md` and `evidence/audit_s1/` (73.0 MB, 41 files).
- Running the game rewrites `wildlens.log` and `photos/*.png`. Both were backed up first and restored; SHA-256 hashes of the restored files were compared with the backups and match. `assets/manifest.csv`, `cache/terrain.bin` and `build/Release/wildlens.exe` hashes are unchanged.

## 3. Actual Project Architecture

### 3.1 Entry point and start-up scene

`src/main.cpp` parses `--res --fullscreen --seed --auto --out --perf`, locates the data root (`findDataRoot()` tries `.`, `..`, `../..`, then the compiled-in `WL_ROOT`), creates a GLFW window (OpenGL 4.5 Core), builds `game::Game`, then loops `Game::frame(dt)`. `Game::init` loads the manifest (count only), builds terrain and scatter (`World::init`), the renderer, wildlife, photo capture, audio and ImGui. The first screen is `Screen::Menu`, rendering the glen from `startPoint()` towards `lochCenter()`. "Enter the glen" calls `Game::startExpedition(preset)` and switches to `Screen::Field`. There is one scene and one terrain; there is no scene or map selector anywhere in the code.

### 3.2 Modules

| Module | Key files | Role | Connected to the running game? |
|---|---|---|---|
| Platform / input | `core/platform.*`, `core/log.hpp` | window, GL loader, `Action` bindings, log file | Yes |
| GL wrappers | `core/gl.*` | RAII buffer/texture/program/framebuffer, GPU timers | Yes |
| Assets | `assets/assets.*`, `format.hpp`, `manifest.*` | `.wlm` model / `.wlt` texture loader, name-keyed cache; manifest parser | Loader yes; manifest parsed for a count only (no licence gating) |
| World | `world/terrain_gen.*`, `world.*`, `rng_scatter.*` | 4097² height grid (1.5 m), masks, environment/time, vegetation scatter, obstacle hash, steering | Yes |
| Renderer | `render/renderer.*`, `terrain_render`, `vegetation`, `sky`, `post` + 28 shaders | forward + prepass, CDLOD terrain, instanced vegetation/impostors, skinned animals, fur shells, water, SSAO, TAA, DoF, bloom, AgX | Yes |
| Wildlife | `wildlife/wildlife.*`, `animation.*`, `perception.*` | 26 animals, 15-state FSM, disturbance meter, rig/clip playback, head look-at | Yes |
| Photography | `photo/optics.*`, `camera_rig.*`, `capture.*`, `evaluate.*` | lens/exposure maths, camera state machine, sub-frame capture, scoring | Yes |
| Game / UI | `game/game.*`, `hud.cpp` | expedition flow, objectives, HUD, viewfinder, menu, review, journal, pause, summary | Yes |
| Audio | `audio/audio.*` | procedural wind/rain/water/steps/shutter/calls | Yes (not auditioned) |
| Tools | `tools/cook` (wl_cook), `tools/realworld/*.py`, `tools/fetch_assets.ps1` | offline data pipeline | Offline only |
| Tests | `tests/tests.cpp` (`wl_tests`, links `wl_logic`) | optics, evaluation, perception, scatter, manifest | Run in this audit |

### 3.3 Runtime data actually read

- `shaders/*` (28 files), `assets/manifest.csv`, `assets/models/*.wlm` (26), `assets/tex/*.wlt` (101), `assets/realworld/{core_height.f32, core_water_sd.f32, far_height.f32, core_mask.png, core_color.png, far_color.png}` and `cache/terrain.bin` (rebuilt from the real-world files when missing or when the seed or version differs).
- All 26 models and all 101 textures are referenced: 77 textures by model materials or source strings, 24 (`terrain_<layer>_{c,n,o}`) by name construction in `render/terrain_render.cpp:51`. No orphan was found by either method.
- `assets_src/` is never read at runtime (grep of `src/` and `shaders/`); only the cooker and `fetch_assets.ps1` use it.
- UI fonts are loaded from `C:/Windows/Fonts` (Segoe UI, Segoe UI Semibold/Light, Consolas) and fall back to ImGui's default font; no font file ships with the project.

### 3.4 Unused, disconnected or stale items

- `Game::lensKit` is declared and never used (no equipment selection).
- The `Death` clip exists in every animal model and is never played.
- `assets/realworld/preview_core.png` (0.7 MB) and `info.json` are not read by the game; `info.json` still carries `lake_elev` and `centroid` fields from a different data build.
- `CMakeLists.txt` and `tools/fetch_assets.ps1` refer to `assets/manifest.json`, which does not exist (the file is `manifest.csv`).
- `build_tools/` is a second, tools-only generated build tree; `build/RelWithDebInfo/` is a leftover configuration folder.
- No duplicate game implementations or competing scene systems were found.

### 3.5 Coordinates and units

World origin is the centre of the DEM tile (57.272 N, 4.965 W); +X east, -Z north, +Y up, right-handed, metres. Yaw 0 faces +Z (south). Terrain core is 6,144 m square. Key places: start (-1152, 768), loch centre (-250, 820). Player clamp is ±0.48 × 6,144 = ±2,949 m.

## 4. Machine and Build Information

| Item | Value | Source |
|---|---|---|
| OS | Windows 11 Home Single Language 10.0.26300 | system query |
| CPU | Intel Core i5-10210U, 4 cores / 8 threads | system query |
| RAM | 15.8 GB | system query |
| GPU / driver | Intel UHD Graphics, driver 30.0.101.3111 | system query; game log |
| OpenGL | 4.5.0 - Build 30.0.101.3111 (Intel) | `wildlens.log` |
| Adapter memory | WMI reports 1 GB (shared system memory); the game's VRAM estimate is 851 MB; the NVIDIA VRAM query is unavailable | system query; log |
| Display / render size | 1920 × 1080 @ 60 Hz; default window and render size 1920 × 1080 | system query; `--res` default |
| Disk | D: 983 GB free | system query |
| Reference hardware in specs | RTX 4050 Laptop, 6 GB | spec; **not present** |
| Compiler / CMake / MSBuild | none installed | PATH and standard-folder search |
| Python | 3.14 with numpy, scipy, Pillow | used only for audit analysis |
| Git | `git` exists; the project folder is not a repository | `git status` |

**Pre-existing log.** The `wildlens.log` that was in the repository root before this audit shows the same GPU and driver (Intel UHD, 30.0.101.3111): start-up in a play session and a photograph of 24 sub-frames taking 8,268 ms. This suggests the game has been run on this class of hardware, not on the reference GPU.

**Build commands from ENGINE_ARCHITECTURE.md s12**

| Command | Valid? | Result here |
|---|---|---|
| `cmake --preset vs2022` | Preset exists (`CMakePresets.json`: VS 2022 x64, `build/`) | **not run**: CMake absent; the existing `build/CMakeCache.txt` has `CMAKE_HOME_DIRECTORY=C:/Users/BHUVAN BAPAT/Downloads/WILDLENS_OPTIMAL_CLAUDE_SPEC`, so a fresh build directory is needed |
| `cmake --build build --config Release` | Targets `wildlens`, `wl_tests`, `wl_cook`, `wl_logic` defined | **not run** |
| `build\Release\wl_tests.exe` | Valid | **ran**: `1452 checks, 0 failures`, exit 0 |
| `build\Release\wildlens.exe` | Valid | **ran** (9 sessions, all exit 0) |

Pre-built artefacts: `build/Release/wildlens.exe` (1,399,296 bytes, SHA-256 `546FECD5...3B00D02`), `wl_tests.exe`, `wl_cook.exe`, `wildlens.pdb`, dated 2026-11-08 11:03.

## 5. Overall Implementation Status

Counts below are computed from the matrix in s6.1 and agree with it. They cover the **251** individual requirements extracted from the eight original specification files.

| Status | Count | Share |
|---|---:|---:|
| IMPLEMENTED AND VERIFIED | 117 | 47 % |
| IMPLEMENTED BUT NOT VERIFIED | 37 | 15 % |
| PARTIALLY IMPLEMENTED | 75 | 30 % |
| PROTOTYPE / APPROXIMATION | 4 | 2 % |
| NOT IMPLEMENTED | 6 | 2 % |
| BLOCKED | 1 | 0 % |
| DEFERRED / NOT REQUIRED | 11 | 4 % |
| **Total audited** | **251** | 100 % |

By source file:

| File | Rows | IV | INV | PART | PROTO | NONE | BLOCK | DEFER |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| CLAUDE.md | 25 | 13 | 3 | 9 | 0 | 0 | 0 | 0 |
| ENGINE_ARCHITECTURE.md | 42 | 19 | 12 | 10 | 1 | 0 | 0 | 0 |
| GRAPHICS_AND_ENVIRONMENTS.md | 27 | 15 | 4 | 6 | 0 | 1 | 0 | 1 |
| IMPLEMENTATION_AND_VERIFICATION.md | 47 | 18 | 9 | 16 | 0 | 2 | 0 | 2 |
| PHOTOGRAPHY_AND_GAMEPLAY.md | 39 | 20 | 5 | 8 | 0 | 2 | 0 | 4 |
| PROJECT_VISION.md | 26 | 15 | 1 | 9 | 0 | 0 | 0 | 1 |
| RESEARCH_AND_ASSETS.md | 19 | 9 | 0 | 6 | 1 | 1 | 1 | 1 |
| WILDLIFE_AND_ANIMATION.md | 26 | 8 | 3 | 11 | 2 | 0 | 0 | 2 |

Legend: IV = implemented and verified; INV = implemented but not verified; PART = partially implemented; PROTO = prototype/approximation; NONE = not implemented; BLOCK = blocked; DEFER = deferred/not required.

**Reading the numbers.** 47 % of the specification rows are implemented and verified, almost all of it in rendering, camera mathematics, evaluation and the expedition flow. The 75 partial rows are concentrated in three themes: licensing/asset records, wildlife depth, and guidance/scope (map size, navigation). The 6 not-implemented rows are eye rendering, equipment selection, a map/binoculars, a licence gate, asset quarantine and photo-metadata tests. The single blocked row is the red deer provenance. 4 rows are prototypes by design (viewfinder DoF gather, procedural audio, alert posture, drink pose). 11 rows are deferred or optional.

**The six additional requirements (separate from the matrix above)**

| Requirement | Status | One-line reason |
|---|---|---|
| REQ1 one best biome | IMPLEMENTED AND VERIFIED (already met) | one terrain, no map selector, no alternative biome assets |
| REQ2 small, well-designed map | NOT IMPLEMENTED | 34.8 km² clamp, 93.8 % walkable, content in ~7 km² |
| REQ3 animal-location navigation | PARTIALLY IMPLEMENTED | heading compass only; 0 of 10 required components complete |
| REQ4 species-specific behaviour | PARTIALLY IMPLEMENTED | generic FSM with family branches; only the hind verified |
| REQ5 zoom and photo quality, ideally 4K | PARTIALLY IMPLEMENTED | optical zoom and thin-lens capture real; capture is 1800 × 1200; assets limit detail |
| REQ6 reduce folder size | NOT IMPLEMENTED (audit complete) | no deletions in Sprint 1 by instruction; plan in s11 |

## 6. Complete Specification Traceability Matrix

### 6.1 Requirement-by-requirement table

Columns: **Verification / evidence** combines the test or scenario with the file, log or screenshot (tags in s2.3). **Missing work → next action** combines what is incomplete with what finishes it. Paths are relative to the repository root. Priority: M = mandatory ("must"/"required"), R = recommended ("should"), O = optional ("may"/"if").

| ID | Source | Requirement | Pri | Implementation location | Status | Verification / evidence | Missing work → next action |
|---|---|---|---|---|---|---|---|
| CL-01 | CLAUDE.md s1 | Playable end-to-end loop: locate wildlife, observe, approach, operate camera, compose, capture, review | M | game/game.cpp Game::frame; game/hud.cpp | PARTIALLY IMPLEMENTED | [R] flow run: menu(0) > field(1) > pause(4) > journal(3) > summary(5) > restart(1). [R] 2 photos captured and reviewed (06_photo_review.png). Locating wildlife has no aid beyond a compass tape. | Add navigation (REQ3); verify a full find-approach-photograph run by a human. |
| CL-02 | CLAUDE.md s1 | Small amount of content made excellent; no giant empty open world | M | world/terrain_gen.hpp kWorldSize=6144; game.cpp:162 player clamp | PARTIALLY IMPLEMENTED | [R] terrain.bin analysis: 37.7 km2 grid, player clamp +-2949 m (34.8 km2), 93.8 % walkable; animals sit in ~7 km2 in the west. | Compact reserve (REQ2). |
| CL-03 | CLAUDE.md s2 | Stack: C++20, OpenGL 4.5 Core, GLSL 4.50, CMake, GLFW, GLAD, GLM, ImGui | M | CMakeLists.txt; third_party/ | IMPLEMENTED AND VERIFIED | [R] log: 'OpenGL: 4.5.0 - Build 30.0.101.3111'. [C] CMAKE_CXX_STANDARD 20, #version 450 core. Source rebuild not reproduced (no CMake/MSVC on this machine). | None. |
| CL-04 | CLAUDE.md s2 | No Unity/Unreal or large framework to avoid graphics work | M | third_party/ (cgltf, glad, glfw, glm, imgui, meshoptimizer, miniaudio, stb) | IMPLEMENTED AND VERIFIED | [C] dependency list; no engine. | None. |
| CL-05 | CLAUDE.md s2 | Detect compiler, GPU, driver, GL version, display, memory before assuming | M | game/game.cpp:31-37 | PARTIALLY IMPLEMENTED | [R] log prints GL version/renderer/vendor; VRAM only via GL_NVX extension, so no VRAM line on Intel; CPU/RAM/display not logged. Gathered manually in this audit. | Log CPU, RAM, display, adapter memory (DXGI) at start. |
| CL-06 | CLAUDE.md s2 | Reference hardware (RTX 4050, 6 GB) is a budget to measure against | R | render/renderer.cpp vramEstimate() | IMPLEMENTED BUT NOT VERIFIED | [R] VRAM estimate 851 MB logged. RTX 4050 not available here; evidence/perf_1920x1080.txt (76.8 fps) records no hardware. | Re-measure on the reference GPU and record hardware. |
| CL-07 | CLAUDE.md s2 | Prefer small well-structured app, not a generic engine | M | src/ (43 files) | IMPLEMENTED AND VERIFIED | [C] modules by responsibility; no engine abstraction layer. | None. |
| CL-08 | CLAUDE.md s2 | Minimise cloud tokens and paid dependencies | M | assets/manifest.csv | IMPLEMENTED AND VERIFIED | [C] CC0 / MIT / Copernicus sources; no paid library. | None. |
| CL-09 | CLAUDE.md s2 | No runtime dependency on cloud APIs; runs offline | M | src/ (no network code) | IMPLEMENTED AND VERIFIED | [C] grep for http/socket/curl in src: none. [R] 9 sessions ran with no credentials. | None. |
| CL-10 | CLAUDE.md s2 | Do not fabricate results, screenshots or status | M | evidence/ | PARTIALLY IMPLEMENTED | [S] evidence/qa/qa_herd_fleeing.png is named 'herd fleeing' but contains no animal; evidence/qa/* shows an older renderer look (purple flowers, different grass); perf file lacks hardware. | Re-capture QA evidence from the current build and record hardware. |
| CL-11 | CLAUDE.md s3 | Authority order; record conflicts in the specs | M | RESEARCH s10; this file s6.2 | IMPLEMENTED AND VERIFIED | [C] licensing conflict recorded in RESEARCH s10; new conflicts recorded in sprint1.md s6.2. | Fold s6.2 decisions into the specs after user review. |
| CL-12 | CLAUDE.md s3 | No extra planning documents | M | repo root | IMPLEMENTED AND VERIFIED | [C] only the eight spec files plus this sprint1.md (explicit user exception). | None. |
| CL-13 | CLAUDE.md s4 | Research before commitment; select a completable scope | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] selection, rejected options and reasons recorded. | None. |
| CL-14 | CLAUDE.md s5 | Per-asset rights verification, attribution, no packaging of unclear assets | M | assets/manifest.csv; wildlife/wildlife.cpp:82 | PARTIALLY IMPLEMENTED | [C] 15 manifest rows; red deer rows are 'demo-only' yet loaded unconditionally; no THIRD_PARTY.md; in-game credit names only Copernicus and Poly Haven (hud.cpp:332). | Licence gate + credits screen (s6.3). |
| CL-15 | CLAUDE.md s6 | Separate simulation, rendering, photography, assets, input, UI, audio | M | src/{core,render,world,wildlife,photo,assets,game,audio} | IMPLEMENTED AND VERIFIED | [C] directory layout and CMake targets (wl_logic has no GL). | None. |
| CL-16 | CLAUDE.md s6 | RAII for GPU/system resources | M | core/gl.hpp | IMPLEMENTED AND VERIFIED | [C] ~Buffer, ~Texture, ~Framebuffer, ~Program destructors. | None. |
| CL-17 | CLAUDE.md s6 | Check shader compile/link with diagnostics | M | core/gl.cpp:114-133 | IMPLEMENTED AND VERIFIED | [C] GetShaderInfoLog/GetProgramInfoLog. [R] 28 shaders compiled in every run with no error. | None. |
| CL-18 | CLAUDE.md s6 | Handle missing assets gracefully; never silently substitute | M | assets/assets.cpp; game.cpp:53 | IMPLEMENTED BUT NOT VERIFIED | [C] errors collected into assetError and shown in the menu. Not exercised (no files may be removed in this sprint). | Add a test that points at an empty data root. |
| CL-19 | CLAUDE.md s6 | Pin dependency versions; reproducible build | M | third_party/; CMakePresets.json | PARTIALLY IMPLEMENTED | [C] versions recoverable from headers: imgui 1.91.9b, GLFW 3.4.0, GLM 1.0.1, miniaudio 0.11.22, meshoptimizer 0.24 (glad/stb/cgltf unversioned). build/CMakeCache.txt points at C:/Users/BHUVAN BAPAT/Downloads/..., so it cannot be reused here. | Record pins in one file; clean-checkout build on a toolchain machine. |
| CL-20 | CLAUDE.md s6 | Deterministic seeds for placement and tests | M | world/rng_scatter.cpp; Pcg32 | IMPLEMENTED AND VERIFIED | [R] --auto determinism twice: hash 17516360008374149607 both runs. [T] scatter tests. | None. |
| CL-21 | CLAUDE.md s6 | Keep frame time, memory, VRAM visible during development | M | game/hud.cpp drawDebug (F3) | IMPLEMENTED BUT NOT VERIFIED | [C] overlay code; [R] --perf prints the same counters. Overlay itself not screenshotted. | Capture F3 screenshot. |
| CL-22 | CLAUDE.md s6 | No premature ECS/render graph/editor | M | world/world.hpp | IMPLEMENTED AND VERIFIED | [C] plain arrays per kind (documented). | None. |
| CL-23 | CLAUDE.md s6 | No placeholder presented as a finished feature | M | photo/evaluate.cpp:112; audio/audio.hpp | PARTIALLY IMPLEMENTED | [S] a landscape frame is shown as '100 / 100' with 0 stars in review (06_photo_review.png); procedural audio is disclosed in a code comment only. | Hide the score for landscapes; label audio in the credits. |
| CL-24 | CLAUDE.md s7 | Work in gated stages | R | ENGINE s12; IMPLEMENTATION s9 | PARTIALLY IMPLEMENTED | [C] gates 0-4 evidenced; gate 5 intentionally skipped; gate 6 (clean build, packaging) incomplete. | See s15. |
| CL-25 | CLAUDE.md s8 | Definition of done: built, run, integrated, exercised; performance claims state hardware and method | M | evidence/perf_1920x1080.txt | PARTIALLY IMPLEMENTED | [E] perf file states resolution, preset, scene, method but not hardware or driver. | Add hardware/driver line to perf output. |
| ARCH-01 | ENGINE_ARCHITECTURE.md s1 | C++20, OpenGL 4.5 Core, GLSL 4.50, CMake, GLFW, GLAD, GLM, Dear ImGui | M | CMakeLists.txt | IMPLEMENTED AND VERIFIED | [R] GL 4.5.0 context created; ImGui UI rendered in all screenshots. | None. |
| ARCH-02 | ENGINE_ARCHITECTURE.md s1 | Pinned dependencies; no network fetch at build/run | M | third_party/ | PARTIALLY IMPLEMENTED | [C] vendored, no fetch at build; no pin manifest (see CL pin row). | Add pin manifest. |
| ARCH-03 | ENGINE_ARCHITECTURE.md s2 | Logical module boundaries (platform, renderer, world, simulation, wildlife, photography, assets, UI/audio, tests/tools) | M | src/* | IMPLEMENTED AND VERIFIED | [C] one directory per boundary. | None. |
| ARCH-04 | ENGINE_ARCHITECTURE.md s3 | Lightweight scene model; documented axes, handedness, scale, camera conventions | M | world/world.hpp; assets/format.hpp; hud.cpp:83 | IMPLEMENTED AND VERIFIED | [C] +X east, -Z north, Y up, right-handed, metres; yaw 0 faces +Z. | None. |
| ARCH-05 | ENGINE_ARCHITECTURE.md s3 | Imported assets normalised through one conversion path, not patched in gameplay | M | wildlife/animation.cpp RigInfo::build; tools/cook | IMPLEMENTED AND VERIFIED | [R] log: yawOff -0.00/0.00 and ground offsets derived per rig, no per-species patches. | None. |
| ARCH-06 | ENGINE_ARCHITECTURE.md s4 | Clear frame sequence (shadows, opaque+sky, vegetation, water, HDR post, UI) | M | render/renderer.cpp renderScene | IMPLEMENTED AND VERIFIED | [R] --perf prints shadow/reflection/prepass/ssao/opaque/water/post timings. | None. |
| ARCH-07 | ENGINE_ARCHITECTURE.md s4 | Defined framebuffer formats, resize handling, correct sRGB, consistent tone mapping | M | render/renderer.cpp Targets::create; shaders/composite.frag | IMPLEMENTED AND VERIFIED | [R] flow run resized 1920x1080 > 1100x640 > 1600x900 (log 'Resized to'); AgX tone curve [C]. | None. |
| ARCH-08 | ENGINE_ARCHITECTURE.md s5 | RAII GL wrappers | M | core/gl.hpp | IMPLEMENTED AND VERIFIED | [C] see CLAUDE RAII row. | None. |
| ARCH-09 | ENGINE_ARCHITECTURE.md s5 | Shader compile/link diagnostics | M | core/gl.cpp | IMPLEMENTED AND VERIFIED | [C]/[R] see CLAUDE row. | None. |
| ARCH-10 | ENGINE_ARCHITECTURE.md s5 | GL debug output in development builds | R | core/gl.cpp enableDebugOutput (#ifndef NDEBUG) | IMPLEMENTED BUT NOT VERIFIED | [C] present; only the Release build exists/was run. | Run a Debug build once a toolchain exists. |
| ARCH-11 | ENGINE_ARCHITECTURE.md s5 | Avoid unnecessary GPU stalls and synchronous readbacks | M | game.cpp:382 fence; photo/capture.cpp:144-179 | PARTIALLY IMPLEMENTED | [R] frame fence limits CPU to one frame ahead. Photo capture is synchronous: 64 sub-frames plus three blocking readbacks froze the game 15-35 s on Intel UHD (log_flow, log_evidence). | Progressive/tiled capture with a progress indicator. |
| ARCH-12 | ENGINE_ARCHITECTURE.md s5 | Cache shared meshes/textures/materials; no duplicate uploads | M | assets/assets.cpp (std::map by name) | PARTIALLY IMPLEMENTED | [R] SHA-256 scan: 24 byte-identical .wlt texture files under different names (pine bark x4, rock-moss sets x3, 19.6 MB in assets/tex) are uploaded separately. | Cooker-level dedupe/alias table. |
| ARCH-13 | ENGINE_ARCHITECTURE.md s5 | Missing/corrupt asset yields actionable error and safe fallback | M | assets/assets.cpp; game.cpp:49-53 | IMPLEMENTED BUT NOT VERIFIED | [C] error strings exist; no fault-injection test. | Add negative test. |
| ARCH-14 | ENGINE_ARCHITECTURE.md s5 | Explicit resource lifetime and thread ownership | M | photo/capture.cpp:315 | IMPLEMENTED BUT NOT VERIFIED | [C] PNG written on a detached thread from a moved pixel copy; GL stays on the main thread. | Join/flush threads at exit. |
| ARCH-15 | ENGINE_ARCHITECTURE.md s6 | glTF 2.0 import with validation of transforms, normals, tangents, UVs, weights, skeleton, channels | M | tools/cook/cook_main.cpp | PARTIALLY IMPLEMENTED | [C] tangents derived when absent, weights re-quantised to sum 255; no validation report for skeleton or animation channels. | Add import validation log. |
| ARCH-16 | ENGINE_ARCHITECTURE.md s6 | Repeatable conversion path (BC compression, mips, mesh optimisation, LOD) without paid DCC | M | tools/cook (wl_cook.exe); build/Release/wl_cook.exe | IMPLEMENTED BUT NOT VERIFIED | [C] meshopt LODs, PN subdivision, BC1/3/5. Cooker not re-run (it rewrites assets/). | Run cook into a scratch dir and diff. |
| ARCH-17 | ENGINE_ARCHITECTURE.md s6 | Source and licence metadata in the asset manifest | M | assets/manifest.csv | PARTIALLY IMPLEMENTED | [C] 7 fields, 15 rows. No date, version, checksum, attribution text or modification notes. CMakeLists.txt and fetch_assets.ps1 cite assets/manifest.json, which does not exist. | Extend manifest; fix stale references. |
| ARCH-18 | ENGINE_ARCHITECTURE.md s7 | Simulation independent of frame rate (fixed step, interpolation) | M | game.cpp:262; wildlife.cpp buildFrame | IMPLEMENTED AND VERIFIED | [R] determinism hash identical across runs. Note: dt is clamped to 0.1 s, so below 10 fps simulation runs slower than real time (observed on Intel UHD). | None. |
| ARCH-19 | ENGINE_ARCHITECTURE.md s7 | Time of day and weather as explicit world state | M | world/world.hpp Environment | IMPLEMENTED AND VERIFIED | [S] three presets; HUD clock 16:33; sun, fog, rain differ in 08/09/10 shots. | None. |
| ARCH-20 | ENGINE_ARCHITECTURE.md s8 | Centralised input actions | M | core/platform.cpp kBindings; Action enum | IMPLEMENTED AND VERIFIED | [R] all scripted runs inject named Actions. | None. |
| ARCH-21 | ENGINE_ARCHITECTURE.md s8 | Mouse sensitivity; basic remapping if practical | O | game/hud.cpp drawPause | PARTIALLY IMPLEMENTED | [C] sensitivity slider; remapping absent. | Remapping optional. |
| ARCH-22 | ENGINE_ARCHITECTURE.md s8 | Camera operation usable while UI visible | M | game/hud.cpp (background draw list) | IMPLEMENTED BUT NOT VERIFIED | [S] viewfinder HUD drawn with scene visible (05b). | None. |
| ARCH-23 | ENGINE_ARCHITECTURE.md s8 | Dev overlay: FPS, GPU timings, entity counts, draws, texture memory, asset-load status | R | game/hud.cpp drawDebug | PARTIALLY IMPLEMENTED | [C] everything except asset-loading status. | Add load status. |
| ARCH-24 | ENGINE_ARCHITECTURE.md s9 | Culling, LOD, instancing, batching, mipmaps, selective streaming | M | render/terrain_render.cpp; vegetation.cpp | PARTIALLY IMPLEMENTED | [R] --perf: 351 draws, 84,346 instances, 39,980 visible trees, 21.6 M triangles. No texture streaming/unloading (698 MB resident). | Streaming is moot once the map is compact. |
| ARCH-25 | ENGINE_ARCHITECTURE.md s9 | Cull/LOD off-screen and distant wildlife | M | render/renderer.cpp:326; wildlife.cpp:549 | IMPLEMENTED BUT NOT VERIFIED | [C] frustum sphere test, LOD 0/1/2 at 40/150 m, 1500 m cutoff. | Measure with 26 animals. |
| ARCH-26 | ENGINE_ARCHITECTURE.md s9 | Track VRAM and texture allocations | M | render/renderer.cpp:202 | IMPLEMENTED AND VERIFIED | [R] 'VRAM estimate 851 MB', 'texture MB 698'. | None. |
| ARCH-27 | ENGINE_ARCHITECTURE.md s10 | Documented configure/build/run path; clean checkout builds | M | CMakePresets.json (vs2022) | IMPLEMENTED BUT NOT VERIFIED | [R] cmake, msbuild, cl absent from PATH and standard folders: configure/build NOT run. build/ cache bound to another user path. | Install VS Build Tools + CMake; configure into a fresh dir. |
| ARCH-28 | ENGINE_ARCHITECTURE.md s10 | Automated tests for pure simulation and photography maths | M | tests/tests.cpp; wl_tests | IMPLEMENTED AND VERIFIED | [T] build/Release/wl_tests.exe: 1452 checks, 0 failures. | Add FSM/capture tests. |
| ARCH-29 | ENGINE_ARCHITECTURE.md s11 | Record major architecture decisions | R | ENGINE s12 | PARTIALLY IMPLEMENTED | [C] scene, forward+prepass, reversed-Z, terrain, importer, trees, photographs, streaming, animation recorded; audio library, quality presets and navigation not. | Add. |
| ARCH-30 | ENGINE_ARCHITECTURE.md s12 | Run commands wl_tests.exe / wildlens.exe valid | M | build/Release/ | IMPLEMENTED AND VERIFIED | [T][R] both executables run from the repo root and exit 0. | None. |
| ARCH-31 | ENGINE_ARCHITECTURE.md s12 | Configure/build commands (cmake --preset vs2022; cmake --build build --config Release) | M | CMakePresets.json | IMPLEMENTED BUT NOT VERIFIED | [C] preset and targets are consistent (wildlens, wl_tests, wl_cook). Not executed: no CMake. | Verify on a toolchain machine. |
| ARCH-32 | ENGINE_ARCHITECTURE.md s12 | Options --res --seed --auto --out --perf | M | main.cpp:161-169 | IMPLEMENTED AND VERIFIED | [R] each used successfully. | None. |
| ARCH-33 | ENGINE_ARCHITECTURE.md s12 | Option --fullscreen and F3 overlay | M | main.cpp:164; game.cpp:397 | IMPLEMENTED BUT NOT VERIFIED | [C] code only. | Test. |
| ARCH-34 | ENGINE_ARCHITECTURE.md s12 | CDLOD terrain over 1.5 m grid plus far ring | M | render/terrain_render.cpp; world/terrain_gen.cpp | IMPLEMENTED AND VERIFIED | [C] quadtree selection + morph. [R] cache/terrain.bin analysed: 4097^2 floats, 1.5 m cell, heights -16..590 m. | None. |
| ARCH-35 | ENGINE_ARCHITECTURE.md s12 | Forward rendering with full depth prepass | M | render/renderer.cpp:444 | IMPLEMENTED AND VERIFIED | [R] prepass 26.1 ms and opaque 66.5 ms timers on Intel. | None. |
| ARCH-36 | ENGINE_ARCHITECTURE.md s12 | Reversed-Z, infinite far plane | M | render/renderer.cpp reversedInfinitePerspective | IMPLEMENTED AND VERIFIED | [S] near grass and 40 km mountains in one frame. | None. |
| ARCH-37 | ENGINE_ARCHITECTURE.md s12 | Pine needles replaced by cards + baked impostors | M | world/world.cpp:144; render/vegetation.cpp | IMPLEMENTED BUT NOT VERIFIED | [S] instanced pines with cards visible (08). Atlas bake not re-run. | None. |
| ARCH-38 | ENGINE_ARCHITECTURE.md s12 | Photograph = averaged lens and time samples | M | photo/capture.cpp:61-115 | IMPLEMENTED AND VERIFIED | [R] 64-sub-frame captures produced 1800x1200 PNGs with settings in review. | None. |
| ARCH-39 | ENGINE_ARCHITECTURE.md s12 | Viewfinder uses a fast gather DoF with the same thin-lens formula | M | shaders/dof.frag; game.cpp:368-371 | PROTOTYPE / APPROXIMATION | [C] 48-tap golden-angle gather, max CoC 42 px. By design an approximation; equivalence with the photo not measured. | Side-by-side CoC comparison test. |
| ARCH-40 | ENGINE_ARCHITECTURE.md s12 | Three-region persistently mapped ring buffers | R | render/renderer.hpp | IMPLEMENTED BUT NOT VERIFIED | [C] present. | None. |
| ARCH-41 | ENGINE_ARCHITECTURE.md s12 | In-place clips, playback rate matched to foot speed; no root motion/IK | M | wildlife/wildlife.cpp:178; animation.cpp | PARTIALLY IMPLEMENTED | [R] clip ground speeds logged. Rate clamp 0.45-2.4 leaves calf Run (needs 2.8x), hare Trot (Walk at 4.5x) and hare Run (foot speed 0.00) mismatched. | Per-clip rate table; add a hare trot/run fix. |
| ARCH-42 | ENGINE_ARCHITECTURE.md s12 | assets_src/ removable for a demo; cache/terrain.bin rebuilds automatically | M | src (no assets_src reference) | IMPLEMENTED BUT NOT VERIFIED | [C] grep: runtime never reads assets_src; terrain cache rebuilds from assets/realworld. Not exercised (no deletions). | Test in a copy of the runtime folder. |
| GFX-01 | GRAPHICS_AND_ENVIRONMENTS.md s1 | Convincing photographic environment (scale, lighting, materials) | M | render/*, shaders/* | IMPLEMENTED AND VERIFIED | [S] 01, 07, 08, 09, 10 and flow_menu: coherent glen, loch, pines, light. | None. |
| GFX-02 | GRAPHICS_AND_ENVIRONMENTS.md s2 | PBR, HDR, sRGB, filmic tone mapper | M | shaders/common.glsl, composite.frag | IMPLEMENTED AND VERIFIED | [C] ORM textures, RGBA16F HDR, AgX. [S] consistent tone in all shots. | None. |
| GFX-03 | GRAPHICS_AND_ENVIRONMENTS.md s2 | Image-based lighting | R | render/sky.cpp envCube | IMPLEMENTED AND VERIFIED | [C] sky-derived cube; no static HDRI. | None. |
| GFX-04 | GRAPHICS_AND_ENVIRONMENTS.md s2 | Sky/sun model; time of day changes sun, colour, shadows, exposure coherently | M | world/world.cpp:13-56; render/sky.cpp | IMPLEMENTED AND VERIFIED | [C] solar position for lat 57.27, day 270; atmosphere LUT. [S] dawn/evening/overcast differ. | None. |
| GFX-05 | GRAPHICS_AND_ENVIRONMENTS.md s3 | Heightfield terrain with chunking and distance LOD | M | render/terrain_render.cpp | IMPLEMENTED AND VERIFIED | [R] runs at all distances. | None. |
| GFX-06 | GRAPHICS_AND_ENVIRONMENTS.md s3 | Biome-aware, mask-driven, seeded vegetation placement | M | world/world.cpp scatterAll | IMPLEMENTED AND VERIFIED | [R] log: 504,381 instances across 18 groups. [T] scatter determinism. | None. |
| GFX-07 | GRAPHICS_AND_ENVIRONMENTS.md s3 | GPU instancing with mesh/material variety and scale/rotation ranges | M | world/world.cpp:144-204 | IMPLEMENTED AND VERIFIED | [R] 3 pine, 6 sapling, 7 rock variants; 351 draws for 84k instances. | None. |
| GFX-08 | GRAPHICS_AND_ENVIRONMENTS.md s3 | LOD and culling for trees, shrubs, rocks, grass | M | world.hpp PlacedGroup; vegetation.cpp | IMPLEMENTED AND VERIFIED | [R] 306 grass patches, impostor distance 260 m, cull distances per group. | None. |
| GFX-09 | GRAPHICS_AND_ENVIRONMENTS.md s3 | Alpha-tested foliage handled; subtle coherent wind | M | shaders/mesh.vert, grass.vert | IMPLEMENTED BUT NOT VERIFIED | [S] stills only; wind motion not observed. | Record a short capture. |
| GFX-10 | GRAPHICS_AND_ENVIRONMENTS.md s4 | Tuned cascaded shadow maps | M | render/renderer.cpp:158 | IMPLEMENTED BUT NOT VERIFIED | [S] 4 cascades x 2048; no acne in stills; temporal stability untested. | Walk test. |
| GFX-11 | GRAPHICS_AND_ENVIRONMENTS.md s4 | Contact cues (AO) | R | shaders/ssao.frag | IMPLEMENTED AND VERIFIED | [R] SSAO pass timed (5.85 ms on Intel). | None. |
| GFX-12 | GRAPHICS_AND_ENVIRONMENTS.md s4 | Measure expensive shadow techniques | M | main.cpp perf block | IMPLEMENTED AND VERIFIED | [R] shadow = 98.7 of ~138 GPU ms on Intel UHD; 5.55 ms in the older perf file. | Low-end preset: fewer cascades. |
| GFX-13 | GRAPHICS_AND_ENVIRONMENTS.md s5 | Distance fog and atmospheric perspective | R | shaders/atmosphere.glsl | IMPLEMENTED AND VERIFIED | [S] haze on far ridges (08, 09). | None. |
| GFX-14 | GRAPHICS_AND_ENVIRONMENTS.md s5 | Volumetric fog / light shafts only if justified | O | - | DEFERRED / NOT REQUIRED | Not implemented; optional. | - |
| GFX-15 | GRAPHICS_AND_ENVIRONMENTS.md s5 | Particles (rain), clouds / procedural sky | O | shaders/particles.*; sky.cpp | IMPLEMENTED AND VERIFIED | [S] 10_overcast_rain shows rain streaks, layered cloud; clouds in every shot. | None. |
| GFX-16 | GRAPHICS_AND_ENVIRONMENTS.md s5 | Wet surfaces | O | shaders/common.glsl applyWetness | IMPLEMENTED BUT NOT VERIFIED | [C] applied in grass, mesh, terrain; no dry/wet comparison made. | A/B shot. |
| GFX-17 | GRAPHICS_AND_ENVIRONMENTS.md s5 | Weather affects visibility, light, ground, vegetation (optionally animals) | M | world.cpp setWeatherPreset | PARTIALLY IMPLEMENTED | [S] fog, light, wetness, wind change. Animal activity unaffected. | Optional. |
| GFX-18 | GRAPHICS_AND_ENVIRONMENTS.md s6 | Water with Fresnel, roughness, depth colour, reflection | M | shaders/water.frag; planar reflection pass | IMPLEMENTED AND VERIFIED | [S] reflections in 08 and 07; shallow colour at shore. | None. |
| GFX-19 | GRAPHICS_AND_ENVIRONMENTS.md s7 | Species-specific animal materials (fur, feathers, eyes) | R | shaders/fur.frag; wildlife.cpp:69-76 | PARTIALLY IMPLEMENTED | [C] shell fur on deer/fox/hare (16-24 mm, drawn when >= 55 px); birds painted plumage only. | Feather/wet shading optional. |
| GFX-20 | GRAPHICS_AND_ENVIRONMENTS.md s7 | Eyes: placement, corneal highlight, gaze direction | R | - | NOT IMPLEMENTED | [C] no eye shader or geometry; eyes are painted texture; gaze is neck/head look-at only. | Eye pass for hero animals. |
| GFX-21 | GRAPHICS_AND_ENVIRONMENTS.md s8 | Restrained post; photography view separated from presentation | M | render/post.cpp; photo/capture.cpp:131-141 | IMPLEMENTED AND VERIFIED | [C] bloom 0.035 view / 0.03 photo; TAA only in view; photo has its own develop chain. | None. |
| GFX-22 | GRAPHICS_AND_ENVIRONMENTS.md s9 | Resolution/VRAM policy: BC formats, mips, streaming/unloading | M | tools/cook; assets/*.wlt | PARTIALLY IMPLEMENTED | [R] BC1/3/5 + mips, 1K animals, 2K terrain. No streaming/unloading; 698 MB textures resident. | Moot once map is compact. |
| GFX-23 | GRAPHICS_AND_ENVIRONMENTS.md s9 | Practical quality presets, measured | M | game.hpp quality; hud.cpp menu | PARTIALLY IMPLEMENTED | [R] Low/Medium/High exist; only High measured (GPU median 138 ms, 5-7 fps at 1080p on Intel UHD). | Measure Low/Medium. |
| GFX-24 | GRAPHICS_AND_ENVIRONMENTS.md s10 | One authored coherent environment; small reserve, not an enormous empty landscape | M | world/* | PARTIALLY IMPLEMENTED | [R] one biome (yes) but 34.8 km2 clamp with content in ~7 km2. | REQ2. |
| GFX-25 | GRAPHICS_AND_ENVIRONMENTS.md s11 | Repeatable screenshots: establishing, mid-distance animal, close-up detail/eyes, viewfinder, dawn/dusk, weather | M | main.cpp evidenceScript | PARTIALLY IMPLEMENTED | [R] script reproduces 01, 08, 09, 10 here; animal shots 02/03/04/07 contain no animal on this machine; [E] original 05b is framed on grass, deer cut off at the bottom edge. | Harness fix (s14 B1). |
| GFX-26 | GRAPHICS_AND_ENVIRONMENTS.md s11 | Inspect for repetition, floating, clipping, shadow artefacts, scale, fog, LOD popping | M | - | IMPLEMENTED BUT NOT VERIFIED | No inspection record; popping not tested. | Add QA checklist run. |
| GFX-27 | GRAPHICS_AND_ENVIRONMENTS.md s9 | No blanket 4K textures; resolution by projected pixel coverage | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] measured decision; terrain 2K, animals 1K, pines 1K. | None. |
| IMPL-01 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 0: inspect repo, machine, state | M | ENGINE s12; this audit | IMPLEMENTED AND VERIFIED | [R] this audit. | None. |
| IMPL-02 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 1: research, rights, scope; record rejected options | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] recorded. | None. |
| IMPL-03 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 2: technical proof | M | - | IMPLEMENTED AND VERIFIED | [R] app loads terrain and an animated animal. | None. |
| IMPL-04 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 3: complete vertical slice including finding the animal | M | - | PARTIALLY IMPLEMENTED | [R] loop runs; finding is unguided. | REQ3. |
| IMPL-05 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 4: quality pass (visible defects, camera inconsistencies, performance) | M | - | PARTIALLY IMPLEMENTED | Open defects listed in s14. | s15. |
| IMPL-06 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 5: controlled expansion | O | - | DEFERRED / NOT REQUIRED | Not done; a second biome now conflicts with REQ1. | - |
| IMPL-07 | IMPLEMENTATION_AND_VERIFICATION.md s1 | Gate 6: package, verify startup/loop, document controls and build steps | M | - | PARTIALLY IMPLEMENTED | Controls shown in-game; no packaged runtime; build steps not reproducible here. | s15 sprint 4. |
| IMPL-08 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Clean configure and build using documented steps | M | - | IMPLEMENTED BUT NOT VERIFIED | Not run (no toolchain). | See ARCH build row. |
| IMPL-09 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Starts without cloud credentials or network | M | - | IMPLEMENTED AND VERIFIED | [R] ran with no credentials. | None. |
| IMPL-10 | IMPLEMENTATION_AND_VERIFICATION.md s2 | No known crash in the core expedition loop | M | main.cpp crashFilter | IMPLEMENTED AND VERIFIED | [R] 9 scripted sessions exit 0, no CRASH log line. No human interactive play-through was possible. | Human soak test. |
| IMPL-11 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Window resize, pause, restart, exit behave | M | - | IMPLEMENTED AND VERIFIED | [R] flow run screens 4, 1, resized, restarted; clean exit. | None. |
| IMPL-12 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Missing assets and shader errors give actionable messages | M | - | IMPLEMENTED BUT NOT VERIFIED | [C] see CLAUDE row. | Negative tests. |
| IMPL-13 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Environment: coherent scale, lighting, terrain, vegetation | M | - | IMPLEMENTED AND VERIFIED | [S] 08, 09, 10. | None. |
| IMPL-14 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Animals: believable ground contact, no persistent clipping/floating | M | wildlife.cpp:491-508 | PARTIALLY IMPLEMENTED | [C] terrain-follow plus pitch/roll from 4 samples; no foot IK; no clipping inspection this sprint. | QA pass with per-animal screenshots. |
| IMPL-15 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Stable shadowing, tone mapping, material response | M | - | IMPLEMENTED BUT NOT VERIFIED | [S] stills only. | Walk test. |
| IMPL-16 | IMPLEMENTATION_AND_VERIFICATION.md s2 | No severe texture repetition, LOD popping or frame artefacts | M | - | IMPLEMENTED BUT NOT VERIFIED | Not tested. | QA. |
| IMPL-17 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Screenshots from the actual running application | M | evidence/ | IMPLEMENTED AND VERIFIED | [S] all viewed images come from the running app. | None. |
| IMPL-18 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Each species passes its animation and behaviour checks | M | - | PARTIALLY IMPLEMENTED | [R] only red deer hind approach/retreat verified. | s9 table. |
| IMPL-19 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Player approach produces the intended simple response (red deer) | M | wildlife.cpp; perception.cpp | IMPLEMENTED AND VERIFIED | [R] run 3: grazing > alert at 57 m (meter 0.55) > flee at 50 m > 8.0 m/s > alert > standing > grazing. | None. |
| IMPL-20 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Animals do not routinely pass obstacles or float | M | world.cpp steer/pushOut | IMPLEMENTED BUT NOT VERIFIED | [C] feeler steering + separation; no violation metric. | Add counters. |
| IMPL-21 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Behaviour stable and reproducible under a fixed seed | M | wildlife.cpp stateHash | IMPLEMENTED AND VERIFIED | [R] identical determinism hash twice. Real-time scripted harnesses are not reproducible (s12). | Make harness fixed-step. |
| IMPL-22 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Lens FOV consistent with sensor assumptions | M | photo/optics.cpp | IMPLEMENTED AND VERIFIED | [T] 50 mm = 26.99 deg, 400 mm = 3.44 deg (36x24 mm sensor). | None. |
| IMPL-23 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Exposure controls interact coherently | M | photo/optics.cpp | IMPLEMENTED AND VERIFIED | [T] EV100 one-stop relations, reciprocity, sunny-16. | None. |
| IMPL-24 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Focus acquisition and capture work reliably | M | photo/camera_rig.cpp:102-152 | IMPLEMENTED BUT NOT VERIFIED | [S] AF-C lock shown green at 39.3 m (05b). Both captured photos focused on grass, not an animal. Reliability across subjects untested. | Subject-focus test. |
| IMPL-25 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Photo review shows the captured result and settings | M | game/hud.cpp drawReview | IMPLEMENTED AND VERIFIED | [S] 06_photo_review: image, settings, histogram, file path. | None. |
| IMPL-26 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Evaluation understandable; does not reward harm | M | photo/evaluate.cpp | IMPLEMENTED AND VERIFIED | [T] harassment row = 0 and explained; close undisturbed shot not penalised. | None. |
| IMPL-27 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Every shipped asset has a verified rights record | M | assets/manifest.csv | PARTIALLY IMPLEMENTED | [C] 12 approved rows; 3 red deer 'demo-only'; procedural audio has no row; libraries covered by LICENSE files in third_party only. | s6.3. |
| IMPL-28 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Attribution included where required | M | hud.cpp:332 | PARTIALLY IMPLEMENTED | [S] menu credits Copernicus and Poly Haven; Terra/Tripo and library licences not shown. | Credits screen. |
| IMPL-29 | IMPLEMENTATION_AND_VERIFICATION.md s2 | Unverified assets excluded from the distributable build | M | wildlife.cpp:82-84 | NOT IMPLEMENTED | [C] red deer models are loaded unconditionally at startup. | Licence gate. |
| IMPL-30 | IMPLEMENTATION_AND_VERIFICATION.md s2 | No asset represented as original or public domain without evidence | M | manifest.csv | IMPLEMENTED AND VERIFIED | [C] statuses and licences stated. | None. |
| IMPL-31 | IMPLEMENTATION_AND_VERIFICATION.md s3 | Performance record: hardware, driver, settings, frame stats, CPU/GPU, draws, instances, VRAM, loading, stutter | M | main.cpp perf block | PARTIALLY IMPLEMENTED | [R] perf output covers all except hardware/driver; startup time is in the log; stutter not analysed. | Add hardware line. |
| IMPL-32 | IMPLEMENTATION_AND_VERIFICATION.md s3 | 1080p baseline on RTX 4050; 1440p if feasible | R | - | IMPLEMENTED BUT NOT VERIFIED | [R] Intel UHD only: GPU p50 138 ms (about 5-7 fps; the game's own counter reads 10.1 because dt is clamped). Reference GPU unavailable. | Measure on reference. |
| IMPL-33 | IMPLEMENTATION_AND_VERIFICATION.md s3 | Scalable quality settings when performance varies | M | renderer.cpp opt.quality | PARTIALLY IMPLEMENTED | [C] three presets; gating limited to fur, reflection, SSAO, sub-frames. | Add shadow/grass/draw-distance tiers. |
| IMPL-34 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Tests: focal length to FOV; exposure relations; deterministic placement | M | tests/tests.cpp | IMPLEMENTED AND VERIFIED | [T] 1452 checks pass. | None. |
| IMPL-35 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Tests: simulation state transitions | M | tests/tests.cpp testPerception | PARTIALLY IMPLEMENTED | [T] disturbance meter alert/flee/settle covered; Wildlife::updateAnimal FSM not tested. | Extract pure brain. |
| IMPL-36 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Tests: photo metadata creation | M | - | NOT IMPLEMENTED | No test; Photo is filled inside GL-dependent capture(). | Separate metadata builder. |
| IMPL-37 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Tests: manifest validation and licence-status checks | M | assets/manifest.cpp | PARTIALLY IMPLEMENTED | [T] parse errors rejected; no check that shipped assets are 'approved'. | Gate test. |
| IMPL-38 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: start and complete an expedition | M | - | PARTIALLY IMPLEMENTED | [R] scripted menu to summary; no objective completed. | Human run. |
| IMPL-39 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: find and photograph each animal | M | - | IMPLEMENTED BUT NOT VERIFIED | Not performed. | Human run. |
| IMPL-40 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: focus, exposure, lens switching, review | M | - | IMPLEMENTED BUT NOT VERIFIED | [R] review verified; lens switching by key not exercised. | Human run. |
| IMPL-41 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: animal response to approach and retreat | M | - | IMPLEMENTED AND VERIFIED | [R] run 3 (red deer hind). | Other species. |
| IMPL-42 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: time/weather transitions | O | - | PARTIALLY IMPLEMENTED | [S] presets verified; no in-session weather transition. | - |
| IMPL-43 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: vehicle traversal | O | - | DEFERRED / NOT REQUIRED | No vehicle. | - |
| IMPL-44 | IMPLEMENTATION_AND_VERIFICATION.md s4 | Manual scenario: resize, pause, restart, shutdown | M | - | IMPLEMENTED AND VERIFIED | [R] flow run. | None. |
| IMPL-45 | IMPLEMENTATION_AND_VERIFICATION.md s5 | Visual evidence set (establishing, medium, close-up, viewfinder, review, weather) | M | evidence/ | PARTIALLY IMPLEMENTED | [S] establishing, viewfinder, review, weather verified; wildlife medium/close-up only from older evidence and not reproduced here. | Re-capture. |
| IMPL-46 | IMPLEMENTATION_AND_VERIFICATION.md s6 | Risk register | R | IMPLEMENTATION s9 | PARTIALLY IMPLEMENTED | [C] 4 risks; omits build portability, low-end GPU, animal-visibility anomaly. | Update. |
| IMPL-47 | IMPLEMENTATION_AND_VERIFICATION.md s8 | Final handoff distinguishing verified / unverified / prototype / deferred / blocked | M | - | PARTIALLY IMPLEMENTED | No handoff in project; sprint1.md supplies one. | - |
| PHOTO-01 | PHOTOGRAPHY_AND_GAMEPLAY.md s1 | Camera is more than a zoom slider; original generic body and UI, no trademarks | M | game/hud.cpp drawViewfinder | IMPLEMENTED AND VERIFIED | [S] 05b/05 HUD; [C] no brand strings. | None. |
| PHOTO-02 | PHOTOGRAPHY_AND_GAMEPLAY.md s2 | Small useful lens selection | M | photo/optics.cpp:11-13 | IMPLEMENTED AND VERIFIED | [C] 24-70 f/2.8, 100-400 f/4.5-5.6, 600 f/4. | None. |
| PHOTO-03 | PHOTOGRAPHY_AND_GAMEPLAY.md s2 | Focal length changes FOV via sensor dimensions | M | optics.cpp fovVertical | IMPLEMENTED AND VERIFIED | [T] see IMPL row. | None. |
| PHOTO-04 | PHOTOGRAPHY_AND_GAMEPLAY.md s2 | Lens switching changes framing and perspective | M | camera_rig.cpp:57; game.cpp:312-314 | IMPLEMENTED BUT NOT VERIFIED | [C] L cycles lens; [S] 60 deg normal view vs 3.4 deg at 400 mm / 2.3 deg at 600 mm. Key press not exercised. | None. |
| PHOTO-05 | PHOTOGRAPHY_AND_GAMEPLAY.md s2 | Aperture as f-number; DoF from focal length, aperture, focus distance, sensor | M | optics.cpp cocMm/depthOfField | IMPLEMENTED AND VERIFIED | [T] CoC zero at focus, grows off focus, shrinks with stop-down; [S] HUD DoF 1.4 m at 600 mm f/5.6, 39.3 m. | None. |
| PHOTO-06 | PHOTOGRAPHY_AND_GAMEPLAY.md s2 | Explain real-time approximations | M | dof.frag; optics.hpp | IMPLEMENTED AND VERIFIED | [C] comments state the approximation. | None. |
| PHOTO-07 | PHOTOGRAPHY_AND_GAMEPLAY.md s3 | Shutter, aperture, ISO, compensation, white balance | M | camera_rig.cpp | IMPLEMENTED AND VERIFIED | [T] ladders, EV, WB gains; [S] HUD fields. | None. |
| PHOTO-08 | PHOTOGRAPHY_AND_GAMEPLAY.md s3 | Highlight/shadow clipping feedback | M | capture.cpp:200-210; ToggleClipWarning | PARTIALLY IMPLEMENTED | [S] histogram with clip markers in review. Live 'Z' warning not observed. | Screenshot Z. |
| PHOTO-09 | PHOTOGRAPHY_AND_GAMEPLAY.md s3 | Shutter speed affects motion blur / freezing | M | capture.cpp:68 | IMPLEMENTED BUT NOT VERIFIED | [C] sub-frame times spread across the exposure. No A/B comparison; the viewfinder shows no motion blur. | A/B test. |
| PHOTO-10 | PHOTOGRAPHY_AND_GAMEPLAY.md s3 | ISO changes exposure and restrained noise | M | optics.cpp noiseSigma | IMPLEMENTED AND VERIFIED | [T] noise rises with ISO; EV relations. | None. |
| PHOTO-11 | PHOTOGRAPHY_AND_GAMEPLAY.md s3 | Controls interact consistently; documented, testable approximation | M | optics.hpp | IMPLEMENTED AND VERIFIED | [T] 1452 checks. | None. |
| PHOTO-12 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Autofocus and manual focus | M | camera_rig.cpp:105-152 | PARTIALLY IMPLEMENTED | [S] AF-C lock; manual focus keys ',' '.' and scroll are code-only. | Test MF. |
| PHOTO-13 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Focus point / subject selection | M | camera_rig.hpp kAfPoints (9) | IMPLEMENTED BUT NOT VERIFIED | [S] AF brackets drawn; point cycling not exercised. | Test. |
| PHOTO-14 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Half-press acquires, full-press captures (distinct) | M | platform.cpp: F and left click | IMPLEMENTED AND VERIFIED | [R] evidence script half-presses, locks (green 39.3 m), then full-presses. | None. |
| PHOTO-15 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Focus confirmation and failure feedback | M | hud.cpp:161-168 | IMPLEMENTED BUT NOT VERIFIED | [S] locked = green shown; failed state untested. | Test. |
| PHOTO-16 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Optional subject tracking | O | camera_rig.cpp:128 | IMPLEMENTED BUT NOT VERIFIED | [C] AF-C keeps following the acquired animal. | - |
| PHOTO-17 | PHOTOGRAPHY_AND_GAMEPLAY.md s4 | Focus drives DoF; no overclaimed AI detection | M | camera_rig.cpp:120-125 | IMPLEMENTED AND VERIFIED | [C] ray + proximity test, described as such. | None. |
| PHOTO-18 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Viewfinder shows lens, settings, meter, focus state | M | hud.cpp:138-237 | IMPLEMENTED AND VERIFIED | [S] 05b. | None. |
| PHOTO-19 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Burst or single-shot mode if implemented | O | - | DEFERRED / NOT REQUIRED | Single shot only. | - |
| PHOTO-20 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Battery/storage only with gameplay meaning | O | - | DEFERRED / NOT REQUIRED | Not present. | - |
| PHOTO-21 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Photo record: image, timestamp, lens, settings, focus target, subject | M | photo/capture.hpp Photo | PARTIALLY IMPLEMENTED | [C] all fields held in memory. The PNG carries no settings (filename has only number and species) and the roll is not persisted across sessions. | Embed metadata / sidecar JSON. |
| PHOTO-22 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Review screen or gallery | M | hud.cpp drawReview | IMPLEMENTED AND VERIFIED | [S] 06. | None. |
| PHOTO-23 | PHOTOGRAPHY_AND_GAMEPLAY.md s5 | Export path and format clear; failure handled | M | capture.cpp:307-324 | IMPLEMENTED AND VERIFIED | [S] path shown; [R] PNG 1800x1200 RGBA written; create_directories error path in code. | None. |
| PHOTO-24 | PHOTOGRAPHY_AND_GAMEPLAY.md s6 | Evaluation beyond proximity (focus, exposure, composition, visibility, motion, moment, background, ethics) | M | evaluate.cpp | IMPLEMENTED AND VERIFIED | [C] 8 weighted rows with notes; [T]. | None. |
| PHOTO-25 | PHOTOGRAPHY_AND_GAMEPLAY.md s6 | Feedback interpretable; no arbitrary bonuses | M | evaluate.cpp | IMPLEMENTED AND VERIFIED | [T] every row has a note. | None. |
| PHOTO-26 | PHOTOGRAPHY_AND_GAMEPLAY.md s10 | Ethical distance affects feedback without invalidating close photographs | M | evaluate.cpp scoreEthics | IMPLEMENTED AND VERIFIED | [T] 20 m undisturbed = same score as 60 m. | None. |
| PHOTO-27 | PHOTOGRAPHY_AND_GAMEPLAY.md s7 | On-foot traversal (no vehicle unless justified) | R | game.cpp updatePlayer | PARTIALLY IMPLEMENTED | [C] walk 1.75, sprint 4.4, crouch 0.85, camera-raised 1.05 m/s; collision with trees/rocks, water and slope blocks. Without navigation, crossing the 5.9 km clamp takes ~56 min. | REQ2/REQ3. |
| PHOTO-28 | PHOTOGRAPHY_AND_GAMEPLAY.md s7 | Vehicle | O | - | DEFERRED / NOT REQUIRED | None included; not justified by a compact reserve. | - |
| PHOTO-29 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Clear location and objective | M | game.cpp buildObjectives | PARTIALLY IMPLEMENTED | [S] six objective titles listed; no locations; the hint says only 'somewhere between you and the loch'. | REQ3. |
| PHOTO-30 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Small set of photographic challenges | M | game.cpp:107 | IMPLEMENTED AND VERIFIED | [S] 6 objectives with star thresholds. | None. |
| PHOTO-31 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Equipment selection | R | game.hpp lensKit | NOT IMPLEMENTED | [C] lensKit is declared and never used; lenses switch in the field. | Remove or implement. |
| PHOTO-32 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Exploration and animal discovery | M | - | PARTIALLY IMPLEMENTED | Animals can be found visually and by panned calls only. | REQ3. |
| PHOTO-33 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Photo review and concise expedition summary | M | hud.cpp drawSummary | IMPLEMENTED AND VERIFIED | [S] flow_summary.png. | None. |
| PHOTO-34 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Free exploration / observation modes | O | hud.cpp 'Keep exploring' | DEFERRED / NOT REQUIRED | Single mode. | - |
| PHOTO-35 | PHOTOGRAPHY_AND_GAMEPLAY.md s8 | Discoverable controls, pause/restart, understandable failure states | M | hud.cpp | PARTIALLY IMPLEMENTED | [S] legend line (15 px, faint) and viewfinder side guide; pause/restart verified. | Brighter legend. |
| PHOTO-36 | PHOTOGRAPHY_AND_GAMEPLAY.md s9 | Field guide / journal | R | hud.cpp drawJournal | IMPLEMENTED AND VERIFIED | [S] flow_journal.png; 8 species notes with sources. | None. |
| PHOTO-37 | PHOTOGRAPHY_AND_GAMEPLAY.md s9 | Compass | O | hud.cpp drawCompass | IMPLEMENTED AND VERIFIED | [S] heading tape and clock in flow_field_hud.png. | None. |
| PHOTO-38 | PHOTOGRAPHY_AND_GAMEPLAY.md s9 | Map / binoculars that aid discovery | O | - | NOT IMPLEMENTED | [C] none. Now mandatory via REQ3. | REQ3. |
| PHOTO-39 | PHOTOGRAPHY_AND_GAMEPLAY.md s9 | UI functional and readable | M | hud.cpp | PARTIALLY IMPLEMENTED | [S] mostly readable; objective list and legend small at 1080p. | Scale option. |
| VIS-01 | PROJECT_VISION.md s1 | Environment, behaviour, camera and review work together; not static animals | M | - | PARTIALLY IMPLEMENTED | [R] animals react; behaviour variety is thin per species (s9). | REQ4. |
| VIS-02 | PROJECT_VISION.md s2 | Loop 1: choose expedition, location, time, equipment | M | hud.cpp drawMenu | PARTIALLY IMPLEMENTED | [S] time/weather preset and quality chosen; one location; no equipment choice. | - |
| VIS-03 | PROJECT_VISION.md s2 | Loop 2-3: learn the environment, travel on foot | M | game.cpp | IMPLEMENTED AND VERIFIED | [R] on-foot movement. | None. |
| VIS-04 | PROJECT_VISION.md s2 | Loop 4: detect wildlife via observation, sound, tracks, binoculars, movement | M | game.cpp updateAudio | PARTIALLY IMPLEMENTED | [C] stereo-panned calls tied to a real animal; no tracks/binoculars/map. | REQ3. |
| VIS-05 | PROJECT_VISION.md s2 | Loop 5: read behaviour and approach without unreasonable disturbance | M | hud.cpp:262-270 | IMPLEMENTED AND VERIFIED | [R] hind cycle; [S] on-screen disturbance note. | None. |
| VIS-06 | PROJECT_VISION.md s2 | Loop 6-7: choose lens/settings; compose, focus, expose, capture | M | photo/* | IMPLEMENTED AND VERIFIED | [R][S] captures completed. | None. |
| VIS-07 | PROJECT_VISION.md s2 | Loop 8: review with settings and useful feedback | M | hud.cpp drawReview | IMPLEMENTED AND VERIFIED | [S] 06. | None. |
| VIS-08 | PROJECT_VISION.md s2 | Loop 9: add photograph/observation to journal or portfolio | M | hud.cpp drawJournal/Summary | PARTIALLY IMPLEMENTED | [C] best score per species and best frame in summary; no thumbnails in journal; nothing persisted. | Persist roll. |
| VIS-09 | PROJECT_VISION.md s2 | Loop playable from beginning to end | M | - | PARTIALLY IMPLEMENTED | See CLAUDE row. | - |
| VIS-10 | PROJECT_VISION.md s3 | One carefully chosen environment with distinct identity | M | world/* | IMPLEMENTED AND VERIFIED | [S] Glen Affric. | None. |
| VIS-11 | PROJECT_VISION.md s3 | Few high-quality, correctly licensed animals | M | assets/models | PARTIALLY IMPLEMENTED | [R] 8 species; 2.0-4.2k source tris (mammals PN-subdivided at cook), 1024 px textures; 3 red deer models demo-only. | REQ5/s6.3. |
| VIS-12 | PROJECT_VISION.md s3 | At least one convincing behaviour sequence | M | wildlife.cpp | IMPLEMENTED AND VERIFIED | [R] hind alert > flee > settle; [C] heron strike/stalk, duck dabble. | None. |
| VIS-13 | PROJECT_VISION.md s3 | Functional camera with multiple focal lengths and meaningful exposure/focus | M | photo/* | IMPLEMENTED AND VERIFIED | [T][S]. | None. |
| VIS-14 | PROJECT_VISION.md s3 | Complete capture and review loop | M | photo/*, hud.cpp | IMPLEMENTED AND VERIFIED | [R][S]. | None. |
| VIS-15 | PROJECT_VISION.md s3 | Time-of-day and/or weather variation | R | world.cpp | IMPLEMENTED AND VERIFIED | [S] 3 presets; clock advances. | None. |
| VIS-16 | PROJECT_VISION.md s3 | One traversal method | M | game.cpp | IMPLEMENTED AND VERIFIED | On foot. | None. |
| VIS-17 | PROJECT_VISION.md s4 | Experience priorities: camera clear; animals believable; environment convincing; stable performance | M | - | PARTIALLY IMPLEMENTED | [R] 5-7 fps on Intel UHD (GPU p50 138 ms); behaviour/visual points above. | s15. |
| VIS-18 | PROJECT_VISION.md s6 | One polished expedition mode preferred over several shallow ones | R | - | IMPLEMENTED AND VERIFIED | [C] single expedition + keep exploring. | None. |
| VIS-19 | PROJECT_VISION.md s6 | Progression optional; no grind | O | - | DEFERRED / NOT REQUIRED | None implemented. | - |
| VIS-20 | PROJECT_VISION.md s7 | Respectful distances; do not reward harassment, chasing, baiting | M | evaluate.cpp; hud.cpp | IMPLEMENTED AND VERIFIED | [T] harassment scores 0 on ethics; animals outrun the player (8 m/s vs 4.4 m/s sprint). | Cornering detection (WILD). |
| VIS-21 | PROJECT_VISION.md s7 | Disturbance communicated clearly; model simple and defensible | M | hud.cpp:262; perception.hpp | IMPLEMENTED AND VERIFIED | [C] one-line field note; single 0-1 meter. | None. |
| VIS-22 | PROJECT_VISION.md s7 | Species notes sourced; facts vs simplified behaviour distinguished | M | hud.cpp:422-434 | PARTIALLY IMPLEMENTED | [S] sources and a disclaimer shown; sources are Wikipedia/NatureScot, not independently checked. | Primary sources. |
| VIS-23 | PROJECT_VISION.md s8 | Cinematic but credible look; no excess bloom, repetitive vegetation, generic HUD | R | - | IMPLEMENTED BUT NOT VERIFIED | [S] looks credible; repetition not assessed. | - |
| VIS-24 | PROJECT_VISION.md s8 | Field UI: settings, focus, meter, lens, map/compass, journal, review | M | hud.cpp | PARTIALLY IMPLEMENTED | All present except a map. | REQ3. |
| VIS-25 | PROJECT_VISION.md s8 | Original camera design, no protected branding | M | - | IMPLEMENTED AND VERIFIED | [C] no brand strings. | None. |
| VIS-26 | PROJECT_VISION.md s9 | Non-goals deferred (many biomes, species, ecosystems, multiplayer, huge world) | M | - | IMPLEMENTED AND VERIFIED | [C] none built, except the oversized map (s2). | REQ2. |
| RES-01 | RESEARCH_AND_ASSETS.md s2 | Research sequence; date checked recorded | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] 2026-11-08. | None. |
| RES-02 | RESEARCH_AND_ASSETS.md s3 | Asset categories not confused (reference vs model vs texture vs audio) | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] satellite data colours geometry only; photographs not used as models. | None. |
| RES-03 | RESEARCH_AND_ASSETS.md s4 | Source families investigated; editorial/Macaulay not assumed free | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] rejections recorded; audio synthesised. | None. |
| RES-04 | RESEARCH_AND_ASSETS.md s5 | Per-asset rights checklist | M | assets/manifest.csv | PARTIALLY IMPLEMENTED | [C] missing date accessed, version, commercial/modification flags, attribution wording. | Extend. |
| RES-05 | RESEARCH_AND_ASSETS.md s5 | Unclear assets classified UNVERIFIED - DO NOT SHIP and not packaged | M | wildlife.cpp:82-84 | PARTIALLY IMPLEMENTED | [C] 'demo-only' used, but the three red deer are required at startup. | Gate. |
| RES-06 | RESEARCH_AND_ASSETS.md s6 | Technical quality gate for 3D candidates (topology, UV, skeleton, clips, eyes, scale) | M | - | PARTIALLY IMPLEMENTED | [R] skeleton, clip, scale and foot-speed data logged; eyes/UV/deformation not re-inspected; stale QA images only. | Re-run animqa. |
| RES-07 | RESEARCH_AND_ASSETS.md s6 | Vegetation/terrain asset checks (tiling, pivots, LOD, wind) | M | - | PARTIALLY IMPLEMENTED | [C] LOD/impostor/wind parameters exist; tiling not assessed. | - |
| RES-08 | RESEARCH_AND_ASSETS.md s6 | Audio asset inspection | M | - | DEFERRED / NOT REQUIRED | No audio assets: all sound is synthesised. | - |
| RES-09 | RESEARCH_AND_ASSETS.md s7 | Texture resolution by projected size; BC compression; stream/unload when useful | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] measured mm-per-pixel analysis recorded. | None. |
| RES-10 | RESEARCH_AND_ASSETS.md s8 | Evidence ledger with required fields | M | assets/manifest.csv | PARTIALLY IMPLEMENTED | [C] 7 of 10 fields (no attribution, modifications, technical notes). | Extend. |
| RES-11 | RESEARCH_AND_ASSETS.md s8 | Source files and checksums preserved where practical | R | assets_src/ | PARTIALLY IMPLEMENTED | [R] sources present (1,263 MB); no checksums stored. | Add. |
| RES-12 | RESEARCH_AND_ASSETS.md s8 | Unverified items quarantined outside the distributable build | M | - | NOT IMPLEMENTED | [C] no quarantine folder or build flag. | Gate. |
| RES-13 | RESEARCH_AND_ASSETS.md s9 | Concluding research decision | M | RESEARCH s10 | IMPLEMENTED AND VERIFIED | [C] recorded. | None. |
| RES-14 | RESEARCH_AND_ASSETS.md s10 | Glen Affric as selected biome implemented | M | world/terrain_gen.cpp; assets/realworld | IMPLEMENTED AND VERIFIED | [S] flow_menu, 08. | None. |
| RES-15 | RESEARCH_AND_ASSETS.md s10 | Animal roster present (red deer x3, fox, hare, heron, mallard, ptarmigan) | M | wildlife.cpp:82-89 | IMPLEMENTED AND VERIFIED | [R] log: all 8 models and clip lists; 'Spawned 26 animals'. | None. |
| RES-16 | RESEARCH_AND_ASSETS.md s10 | Real-world data (Copernicus DEM, Sentinel-2) used and attributed | M | assets/realworld; hud.cpp:332 | IMPLEMENTED AND VERIFIED | [R] files load; [S] credit in menu. | None. |
| RES-17 | RESEARCH_AND_ASSETS.md s10 | Red deer provenance gap resolved or kept demo-only | M | manifest.csv rows 1-3 | BLOCKED | [C] still 'demo-only'. Cannot be resolved locally: needs upstream (Terra authors) confirmation, or replacement; no download allowed this sprint. | Contact upstream or replace. |
| RES-18 | RESEARCH_AND_ASSETS.md s10 | Audio: procedural, stylised, labelled | R | audio/audio.cpp | PROTOTYPE / APPROXIMATION | [C] synthesised wind, rain, water, steps, shutter, calls. Output not auditioned here. | Licensed recordings later. |
| RES-19 | RESEARCH_AND_ASSETS.md s10 | Animal meshes ~4k triangles with procedural rigs, PN-smoothed | M | tools/cook:903; assets/models | IMPLEMENTED AND VERIFIED | [R] GLB parse: 1,998-4,199 triangles, 18-25 joints; .wlm 1.3-2.7 MB after PN level 2 (mammals). | None. |
| WILD-01 | WILDLIFE_AND_ANIMATION.md s1 | Small roster with inspected assets | M | - | IMPLEMENTED AND VERIFIED | [R] GLB parse and startup rig report. | None. |
| WILD-02 | WILDLIFE_AND_ANIMATION.md s2 | Acceptance inspection (anatomy, topology, UV, eyes, weights, clips, scale, licence) | M | - | PARTIALLY IMPLEMENTED | [R] clips/scale/skeleton yes; deformation/eyes only in stale QA images; licence partial. | Re-run. |
| WILD-03 | WILDLIFE_AND_ANIMATION.md s2 | Reject visually weak or legally ambiguous assets | M | - | PARTIALLY IMPLEMENTED | [S] AI-generated coats look blotchy at close range (original 0001_RedDeerStag.png); red deer provenance ambiguous but kept. | Replace hero assets. |
| WILD-04 | WILDLIFE_AND_ANIMATION.md s3 | Skeletal animation with playback, blending, transitions | M | wildlife/animation.cpp | IMPLEMENTED AND VERIFIED | [R] 4-8 clips per species load; cross-fade in AnimPlayer. | None. |
| WILD-05 | WILDLIFE_AND_ANIMATION.md s3 | Blend spaces where clips support them | O | - | DEFERRED / NOT REQUIRED | Rate scaling only. | - |
| WILD-06 | WILDLIFE_AND_ANIMATION.md s3 | Deliberate root-motion vs in-place decision | M | ENGINE s12 | IMPLEMENTED AND VERIFIED | [C] in-place. | None. |
| WILD-07 | WILDLIFE_AND_ANIMATION.md s3 | Avoid foot sliding, ground penetration, floating, pose snaps, synchronised loops | M | wildlife.cpp:114,178 | PARTIALLY IMPLEMENTED | [C] loops desynchronised at spawn; foot sliding risk where rate is clamped (see ARCH row); no visual inspection. | Foot-slide QA. |
| WILD-08 | WILDLIFE_AND_ANIMATION.md s3 | Terrain-aware placement or modest IK | M | wildlife.cpp:497-504 | PARTIALLY IMPLEMENTED | [C] body pitch/roll from four height samples; no foot IK. | Optional. |
| WILD-09 | WILDLIFE_AND_ANIMATION.md s3 | Retargeting validated per species | M | - | IMPLEMENTED AND VERIFIED | [C] none used: native rigs. | None. |
| WILD-10 | WILDLIFE_AND_ANIMATION.md s4 | Finite-state machine behaviour | M | wildlife.hpp Behaviour (15 states) | IMPLEMENTED AND VERIFIED | [C][R]. | None. |
| WILD-11 | WILDLIFE_AND_ANIMATION.md s4 | States: idle/alert, locomotion, feed, drink, rest, groom, look, flee, species actions | M | wildlife.cpp:353-483 | PARTIALLY IMPLEMENTED | [C] all but rest/sleep, groom, listen. | Species profiles. |
| WILD-12 | WILDLIFE_AND_ANIMATION.md s4 | Alert posture | M | wildlife.cpp:192 | PROTOTYPE / APPROXIMATION | [C] Idle clip at 0.6x plus neck/head look-at (max 70 deg): no dedicated head-up or alert pose clip. | Pose layer. |
| WILD-13 | WILDLIFE_AND_ANIMATION.md s4 | Drink behaviour | M | wildlife.cpp:193 | PROTOTYPE / APPROXIMATION | [C] reuses the Eat clip. | Drinking pose. |
| WILD-14 | WILDLIFE_AND_ANIMATION.md s4 | Transitions from timers, needs, stimuli, terrain, clip availability | M | wildlife.cpp | PARTIALLY IMPLEMENTED | [C] timers/stimuli/terrain yes; no needs. | Optional. |
| WILD-15 | WILDLIFE_AND_ANIMATION.md s4 | Deterministic behaviour under a fixed seed | M | wildlife.cpp stateHash | IMPLEMENTED AND VERIFIED | [R] hash. | None. |
| WILD-16 | WILDLIFE_AND_ANIMATION.md s5 | Perception: distance, visibility, noise, approach direction | M | perception.cpp; wildlife.cpp:251-266 | PARTIALLY IMPLEMENTED | [C] distance, 3-sample terrain LOS, player speed as noise, wind scent, view cone, crouch; shutter noise and approach heading absent. | REQ4. |
| WILD-17 | WILDLIFE_AND_ANIMATION.md s5 | Responses: alert, pause, move away, return to normal | M | wildlife.cpp | IMPLEMENTED AND VERIFIED | [R] red deer hind full cycle; other species unverified. | Per-species tests. |
| WILD-18 | WILDLIFE_AND_ANIMATION.md s5 | Transparent, non-chaotic; do not reward chasing or cornering | M | perception.cpp | PARTIALLY IMPLEMENTED | [C] one meter; flee speed exceeds sprint; cornering not detected. | Add. |
| WILD-19 | WILDLIFE_AND_ANIMATION.md s6 | Spawn in plausible habitat zones | M | wildlife.cpp findNear | IMPLEMENTED AND VERIFIED | [C] height/slope/forest-mask limits; herons in 0.08-0.42 m shallows; mallards on 0.3-5 m water; ptarmigan 100-600 m. | None. |
| WILD-20 | WILDLIFE_AND_ANIMATION.md s6 | Time/weather influence on activity | O | - | DEFERRED / NOT REQUIRED | - | - |
| WILD-21 | WILDLIFE_AND_ANIMATION.md s6 | At most one or two representative interactions | O | wildlife.cpp:272 | IMPLEMENTED BUT NOT VERIFIED | [C] herd leader/follower with shared flee; propagation not observed. | Observe. |
| WILD-22 | WILDLIFE_AND_ANIMATION.md s7 | Navigation: not through rocks, trees, water edges, each other; terrain and slope considered | M | world.cpp:93; wildlife.cpp:215 | IMPLEMENTED BUT NOT VERIFIED | [C] 12-angle feeler steering, separation force, pushOut; no violation metric. | Add counters. |
| WILD-23 | WILDLIFE_AND_ANIMATION.md s8 | Audio tied to visible behaviour, spatialised | R | game.cpp:219-255 | IMPLEMENTED BUT NOT VERIFIED | [C] pan from a random real animal; not tied to behaviour state. | - |
| WILD-24 | WILDLIFE_AND_ANIMATION.md s9 | Distance-based update rate, animation LOD, cap on high-detail characters | R | wildlife.cpp:517-558 | PARTIALLY IMPLEMENTED | [C] render LOD only; all 26 animated every frame; no cap. | Fine at this count. |
| WILD-25 | WILDLIFE_AND_ANIMATION.md s10 | Per-species QA scene (idle/alert, speeds, start/stop, action, approach/retreat, slopes, close-up, LOD) | M | main.cpp --auto behaviour/animqa | PARTIALLY IMPLEMENTED | [R] hind approach/retreat only. animqa frames in this audit contain no animal (s14). | Fix harness; extend per species. |
| WILD-26 | WILDLIFE_AND_ANIMATION.md s10 | A species is implemented only when minimum behaviours and checks pass | M | - | PARTIALLY IMPLEMENTED | See s9: no species except the red deer hind has a verified reaction cycle. | s15. |

Totals check: IV 117, INV 37, PART 75, PROTO 4, NONE 6, BLOCK 1, DEFER 11 = 251 rows.

### 6.2 Conflicts between the original specifications and the six requirements

The latest requirements take precedence (instruction order in the audit brief). None of the conflicts below was silently dropped.

| # | Original text | New requirement | Resolution recorded here |
|---|---|---|---|
| C1 | PROJECT_VISION s3 lists ten candidate biomes; GRAPHICS s10 asks to select one | REQ1: only Glen Affric | No code conflict: only Glen Affric exists. The candidate list is background only, not a backlog. |
| C2 | ENGINE s12: CDLOD over a 1.5 m, 6.1 km DEM grid | REQ2: a much smaller playable reserve | REQ2 wins. The 6.1 km DEM may remain as source data and distant backdrop, but the playable area, spawns and scatter should be reduced (s7 REQ2). ENGINE s12 should be amended after the user confirms the dimensions. |
| C3 | PHOTOGRAPHY s9 and VISION s8: map/compass optional, "useful only if it contributes" | REQ3: navigation is mandatory | REQ3 wins; PHOTO map row is now mandatory. |
| C4 | RESEARCH s7 and GRAPHICS s9: no blanket 4K textures | REQ5: genuine 4K capture where possible | Compatible if "4K" means output resolution plus hero-asset detail, not 4K textures everywhere. Keep the VRAM policy; raise only hero-animal detail. |
| C5 | WILDLIFE s5: simple, transparent proximity model | REQ4: species-specific reactions | Compatible: keep one meter, add a per-species profile table (reaction style, thresholds, recovery). |
| C6 | IMPLEMENTATION s1 Gate 5: add a second environment or more species | REQ1: single environment | Gate 5 now means more species or content inside Glen Affric only. |
| C7 | CLAUDE s3: no additional planning documents | user request for `sprint1.md` | Explicit user exception; one file only. |
| C8 | CLAUDE s5, IMPLEMENTATION s2: unverified assets excluded from the distributable build | RESEARCH s10 and the manifest: red deer are `demo-only` yet required at start-up | **Open:** requires a user decision (demo-only distribution, or replace/clear the red deer). Not resolvable by the audit. |
| C9 | CLAUDE s2: RTX 4050 6 GB is the reference budget | the user's machine is an Intel UHD iGPU (log evidence) | Add a low-end quality preset and set targets for the actual hardware (s15 S2-06). |

### 6.3 Asset and licence audit

Status words: **approved** is the manifest's status; this audit did not re-verify upstream licence pages (no network use) and cannot find `THIRD_PARTY.md` locally. Statuses therefore reflect the project's own record.

| Asset | Used at runtime | Format / quality (measured) | Rig and clips | Licence per manifest | Attribution in game | Redistribution |
|---|---|---|---|---|---|---|
| RedDeerStag | Yes (2 instances) | GLB 0.89 MB, 4,199 tris, 1024² albedo/normal, 512² ORM; cooked `.wlm` 2.68 MB (PN level 2 at LOD0) | 25 joints; Idle, Walk, Trot, Run, Eat, Death | MIT repo + Tripo paid-plan output; **not individually listed upstream** | No (menu credits only Copernicus, Poly Haven) | **Demo only. Do not ship publicly.** |
| RedDeerHind | Yes (4) | 3,600 tris | 23 joints; same clips | same | No | Demo only |
| RedDeerCalf | Yes (2) | 3,200 tris | 23 joints; same clips | same | No | Demo only |
| Fox | Yes (2) | 2,800 tris | 24 joints; Idle, Walk, Trot, Run, Eat, Death | MIT + Tripo paid-plan output, `approved` | No | Per manifest; upstream not re-verified |
| MountainHare | Yes (4) | 2,400 tris; no ORM map | 22 joints; Idle, Walk, Run, Eat, Death (no Trot) | same | No | Per manifest |
| Heron | Yes (2) | 3,000 tris | 20 joints; Idle, Walk, Strike, Fly, Death | same | No | Per manifest |
| Mallard | Yes (6) | 2,200 tris | 19 joints; Float, Swim, Dabble, Fly, Death | same | No | Per manifest |
| Ptarmigan | Yes (4) | 1,998 tris | 18 joints; Idle, Walk, Run, Peck, Fly, Death | same | No | Per manifest |
| Pine tree scans, saplings, rocks, ferns, stump, terrain PBR layers | Yes | Poly Haven; 1K-2K textures cooked to BC | n/a | CC0 | Menu: "Scans: Poly Haven (CC0)" | Suitable (CC0) |
| Copernicus DEM GLO-30 | Yes (terrain) | 1025² core + 1025² far ring | n/a | free with attribution | Menu credit present | Suitable with credit |
| Sentinel-2 L2A 2024-09-18 | Yes (colour/masks) | 10 m, processed | n/a | free, full and open with attribution | Menu credit present | Suitable with credit |
| Libraries (GLFW 3.4, GLM 1.0.1, ImGui 1.91.9b, miniaudio 0.11.22, meshoptimizer 0.24, cgltf, stb, glad) | Yes | vendored in `third_party/` | n/a | LICENSE files exist for cgltf, GLFW, GLM, ImGui, meshoptimizer, miniaudio; none found by name for stb, glad | No | Needs a NOTICE/credits file for a release |
| Audio | Yes | fully procedural | n/a | no third-party audio | n/a | No rights issue; stylised |

**Answers to the audit questions.** The red deer provenance concern still applies unchanged. It is not true that every asset is cleared for public distribution. The three red deer models (the hero species of the whole game) are the only items the project itself marks unfit for public release. No replacement was acquired.

## 7. Six Additional Requirements — Detailed Audit

### REQ1 — Keep only one best biome

**Status: already met (IMPLEMENTED AND VERIFIED).**

**Current implementation.** `world::generateTerrain` reads one data set (`assets/realworld`, Glen Affric). `World::init` runs it once. There are no scene descriptors, no alternate terrain files, no map-select widget in `hud.cpp:292-336` and no scene-switch code in `main.cpp`, `game.cpp` or `hud.cpp` (read in full). The menu's only environment choice is three **time and weather presets** of the same terrain (`Environment::setWeatherPreset` 0/1/2).

**Verified functionality.** [R] Every run loaded the same terrain: seed 20261108, cache version 14, 4097² heights between -16 and 590 m. [S] Menu text names "Terrain and land cover of Glen Affric, Scotland". `ls assets/` shows only `models`, `realworld`, `tex`: nothing for any other biome.

**Missing functionality.** Nothing structural. Two soft points: (a) the three presets could be mistaken for "multiple environments" — they are lighting/fog/rain states, not maps, but this is the user's call; (b) older specification wording still lists ten candidate biomes (conflict C1).

**Problems discovered.** None for this requirement.

**Source references.** `world/terrain_gen.hpp:11-17`, `terrain_gen.cpp:226-310`, `world/world.cpp:58-73`, `game/hud.cpp:292-336`, `game/game.cpp:118-134`.

**Relevant assets.** `assets/realworld/*` (22.6 MB), 26 models, 101 textures: all needed to retain Glen Affric. `assets_src/` holds only Glen Affric material as well. There are no alternative-biome assets to remove, so the cleanup list for REQ1 is empty.

**Runtime evidence.** `evidence/audit_s1/flow/flow_menu.png`, `evidence/audit_s1/shots/08_loch_reflection.png`.

**Recommended implementation.** No code. Optionally relabel the menu group "Time and weather" so it cannot read as an environment choice, and amend GRAPHICS s10 / VISION s3 to say Glen Affric is the only biome.

**Acceptance criteria.** (1) Exactly one terrain data set under `assets/`. (2) No code path loads another terrain or scene. (3) Menu offers no map selector. (4) Credits name only Glen Affric data sources.

### REQ2 — Make the map small and well designed

**Status: NOT IMPLEMENTED.**

**Current implementation (measured from `cache/terrain.bin`, [R]).**

| Quantity | Value |
|---|---|
| DEM-derived core terrain | 6,144 m × 6,144 m = 37.7 km², 4097² vertices at 1.5 m |
| Far ring | 48 km square, 1025² low-res mesh (distant mountains only) |
| Playable limit | `Game::updatePlayer` clamps to ±0.48 × 6,144 = ±2,949 m = 34.8 km² (92.2 % of the grid) |
| Terrain that blocks the player (water below -0.7 m or slope above 0.55) | 6.2 % of the grid is water; walkable by that rule 32.6 km² (93.8 % of the clamped box); 32.5 km² reachable from the start |
| Relief | -16 m (loch bed) to 590 m; start 27.9 m; loch centre -16 m |
| Largest water body | 2.27 km² (the loch), x -903..2949, z -1947..1173 |
| Vegetation | 504,381 scattered instances over the whole 37.7 km² (about 13,400 per km²) |
| Player speeds | walk 1.75, sprint 4.4, crouch 0.85, camera raised 1.05 m/s |
| Crossing the clamp | 5.9 km → about 56 min walking, 22 min sprinting |
| Boundary | invisible clamp at ±2,949 m; terrain blends to the far ring from ±2,892 m; no in-world boundary cue |

**Where the content actually is.** Spawn anchors come from `Wildlife::spawnAll` (centre of the search, search radius). Straight-line distance from the start (-1152, 768):

| Content | Anchor (x, z) m | Search radius | Distance from start | Walk (1.75 m/s) | Sprint (4.4 m/s) |
|---|---|---:|---:|---:|---:|
| Fox 1 | (-1012, 608) | 200 | 213 m | 2.0 min | 0.8 min |
| Hares ×4 | (-1282, 448) | 120 | 345 m | 3.3 | 1.3 |
| Red deer herd (hind, stag, 3 hinds, 2 calves) | (-1312, 348) | 320 | 449 m | 4.3 | 1.7 |
| Heron 1 | (-510, 930) | 300 | 662 m | 6.3 | 2.5 |
| Mallards ×6 | (-370, 800) | 140 | 783 m | 7.5 | 3.0 |
| Bachelor stag | (-1852, -132) | 400 | 1,140 m | 10.9 | 4.3 |
| Heron 2 | (-10, 640) | 300 | 1,149 m | 10.9 | 4.4 |
| Fox 2 | (-10, 1240) | 300 | 1,236 m | 11.8 | 4.7 |
| Ptarmigan ×4 (hillside, 100-600 m height band) | (-1452, -732) | 500 | 1,530 m | 14.6 | 5.8 |

Bounding box of all anchors including radii: x -2252..290, z -1232..1540, about 2.5 km × 2.8 km = 7.0 km². Exact individual positions are chosen by `findNear` and are not logged. About 80 % of the clamped playable area (27.8 of 34.8 km²) lies outside every animal anchor box.

**Verified functionality.** Heightfield, CDLOD, scatter and the clamp work. **Missing:** an authored reserve boundary; spawn and content density matched to a small area; any in-world sense of where the reserve ends. **Problems:** the six objectives lie 0.2-1.2 km from the start (the ptarmigan, 1.5 km away on a hillside, is not an objective) and nothing tells the player where; most of the 34.8 km² is empty moor.

**Source references.** `world/terrain_gen.hpp:11-17`, `terrain_gen.cpp:138-139,268-272`, `world/world.cpp:118-208`, `game/game.cpp:153-165`, `wildlife/wildlife.cpp:129-176`.

**Recommended dimensions** (candidate boxes evaluated on the real heightfield):

| Candidate | Extent (x, z m) | Area | Height range | Water | Ground above 200 m |
|---|---|---:|---|---:|---:|
| E | -1500..-300, 200..1400 | 1.44 km² | -16..96 m | 16.7 % | 0 % |
| A | -1900..-400, -100..1400 | 2.25 km² | -16..204 m | 8.5 % | 0 % |
| **B (recommended)** | **-2000..0, -400..1600** | **4.00 km²** | -16..322 m | 9.6 % | 2.5 % |
| C | -2100..-100, -500..1900 | 4.80 km² | -16..368 m | 7.1 % | 4.0 % |
| D (all anchors) | -2252..290, -1232..1540 | 7.05 km² | -16..431 m | 7.2 % | 16.1 % |

**Recommendation: a 2.0 km × 2.0 km reserve (candidate B, 4.0 km²)**, about 11 % of today's playable area. It contains the start, the herd, hares, fox 1, the western loch basin, both heron areas and the mallards. Longest straight-line distance start-to-objective would be about 1.2 km (11 min walking, 4.5 min sprinting), typical objective 350-800 m (3-8 min). Ptarmigan need ground above 200 m, which exists only in the north-west corner of B (2.5 % of its area, up to 322 m): re-anchor them there, or extend B north to z = -800 (candidate C-like, 4.8 km²). Re-anchor the bachelor stag and fox 2 inside the box. Prefer a densely authored reserve: more rocks, shore detail, hides and trails per km², since the same scatter budget now covers one ninth of the area.

**What to retain.** All of `assets/` (models, textures, `realworld`), CDLOD, the far-ring backdrop (keeps the Highland skyline), time/weather presets. **What can be reduced.** Playable clamp; scatter generation outside the reserve (about 89 % of the 504k instances by area ratio: an estimate); spawn anchors. Optionally crop `core_height.f32`, masks and `terrain.bin` (64 MB today; roughly 12 MB for a 2.4 km core at 1.5 m: an estimate) — this requires re-running `tools/realworld/build_realworld.py`, so it is a later step.

**Potential performance gains.** Scatter and start-up cost scale with area; draw-call and instance counts depend on the visible region and will fall less. With a hard boundary, the far hills still render but the 5.9 km of CDLOD detail does not matter. The dominant cost on Intel UHD is the shadow pass (98.7 of ~138 ms), which this change does not help; that needs a low-end preset (s15 S2-06).

**Dependencies affected.** `kWorldSize` (hash grid 384² cells, 2049² mask, CDLOD root, `worldToUv` in shaders), `startPoint()`/`lochCenter()`, spawn anchors, `steer()` edge test (0.47 × world), `scatterAll` bounds (`lo/hi` 70 m inset), player clamp, minimap transform (REQ3), `terrain.bin` version/seed key. A first step that touches none of the data: restrict the player clamp, spawns and scatter to the rectangle and add a soft visual boundary.

**Acceptance criteria.** (1) Playable rectangle 2.0 km × 2.0 km (or the dimensions the user confirms), enforced with a visible, soft boundary. (2) Every spawn anchor and its search radius lie inside it. (3) A scripted run from the start reaches the herd, a heron and the last objective within a stated time budget. (4) Start-up time and instance count are reported before/after. (5) Unit test: boundary function and spawn-in-bounds check.

### REQ3 — Animal-location navigation system

**Status: PARTIALLY IMPLEMENTED (heading only).**

**Current implementation.** `hud.cpp:79-104` draws a heading tape with N/NE/E... and the in-game clock. `hud.cpp:106-116` lists six objectives as text. `drawHud` also shows a one-line disturbance note and a controls legend. `game.cpp:133` gives a hint: "The red deer herd is somewhere between you and the loch." The only directional cue to animals is a stereo-panned ambient call (`game.cpp:219-255`). The player's world coordinates are not displayed anywhere.

**Component audit.**

| # | Required component | Present? | Evidence |
|---|---|---|---|
| 1 | Minimap or compact navigation map | **Missing** | [C] no map/minimap code in `src/` |
| 2 | Optional larger map | **Missing** | [C] |
| 3 | Current player position | **Missing** | [C] `playerPos()` exists but is not drawn |
| 4 | Player direction and heading | **Partial** | [S] compass tape in `flow_field_hud.png`; no map arrow |
| 5 | Animal location markers | **Missing** | [C] |
| 6 | Marker for the currently tracked animal | **Missing** | [C] no tracked-objective concept (`Objective` has only `speciesId`) |
| 7 | Distance to the selected animal | **Missing** | [C] |
| 8 | Visible destination indication | **Missing** | [C] hint text only |
| 9 | Map boundaries and legend | **Missing** | [C] |
| 10 | Marker follows the moving animal | **Missing** (data is ready: `Animal::pos` updates every 1/30 s) | [C] |

**Existing parts that can be extended rather than replaced.** The compass bearing math (`hud.cpp:83-84`); the ImGui background draw list; `Wildlife::animals()` with `pos` in world metres, `sp->id`, `behaviour`, `dist.awareness`; `Objective::speciesId`; `Game::sighted`; the world→texture transform `p = (uv - 0.5) × kWorldSize` that `core_color.png` (Sentinel-2, 1025²) and the 2049² mask already use, so a map backdrop needs no new asset; `World::groundHeight`/`isWater`.

**Missing functionality and problems.** Everything in the table above. Because the map is 5.9 km wide and the six objectives are 0.2–1.2 km away (REQ2), the player cannot tell where to go. The objective list shows species but never positions.

**Recommended implementation.**

- A pure `MapProjection` (world metres ↔ map pixels, rotation optional) in `wl_logic`, unit-tested.
- Backdrop baked once at start from the reserve rectangle: Sentinel-2 colour for land, flat colour for water (`h < 0`), a hill-shade from the height field, contour lines every 25 m.
- Minimap (corner, ~220 px, rotates with heading or north-up toggle) and a full map on `M`: player arrow with view cone; reserve boundary; scale bar; north; legend.
- Objective tracking: `T` (or click) selects an objective. The marker, a distance readout (metres, plus walking ETA), and a compass-tape diamond at the target bearing follow the **live** nearest individual of that species (`wild.nearest`), not its spawn point.
- Two guidance modes: *Easy* (exact live marker, default, matches "straightforward") and *Field* (last-seen position plus a shrinking uncertainty circle) for later.
- Other animals: dim family icons only after they have been sighted (`Game::sighted`).

**Acceptance criteria.** (1) Map shows the player at the correct world position (error < 1 map pixel; unit test of the projection and a screenshot). (2) Tracked marker equals `Animal::pos` of the tracked animal every frame, including after the animal flees (scripted run logging both). (3) Distance equals the 3D horizontal distance within 0.5 m. (4) Boundary and legend visible; map toggles with `M` without breaking mouse capture. (5) Selecting each of the six objectives shows a marker. (6) Map draw cost < 0.5 ms CPU at 1080p.

### REQ4 — Believable, species-specific animal behaviour

**Status: PARTIALLY IMPLEMENTED.**

**Current implementation.** One `Wildlife::updateAnimal` (`wildlife.cpp:242-510`) drives all 26 animals through 15 states (`Behaviour` enum). A disturbance meter (`perception.cpp`) rises with proximity, player speed, wind scent, visibility and view cone; thresholds are Calm → Alert at 0.35, Alert → Flee at 0.85, Flee ends after 9 s then Alert/Calm, Alert → Calm below 0.15. Species differ through (a) a `SenseProfile` of four numbers (notice radius, flee radius, settle rate, view weight), (b) family-specific idle/wander tables, and (c) a switch: ground animals run away, birds take off. Deer followers copy the leader's flight. Head and neck look at the player while alert (procedural, up to 70°).

**Verified functionality.**

- [T] Disturbance meter: far = no rise; running louder than walking; crouch quieter; upwind noisier than downwind; approach reaches alert then flee; retreat decays to Calm below 0.15.
- [R] `--auto determinism` twice: identical state hash (17516360008374149607).
- [R] `--auto behaviour` run 3 (720p, completed): hind grazing at 143.7 m → alert at 57.2 m (meter 0.55) → flee at 49.6 m (speed 1.5 → 8.0 m/s within ~2 samples) → still fleeing at 99.3 m → on retreat, alert at ~203 m → standing at 242 m (meter 0.13) → grazing at 266 m. That is a complete approach/flee/recovery cycle for **one** species (log `evidence/audit_s1/log_behaviour_run3.txt`).
- Runs 1 and 2 of the same script froze their readings at one value for the rest of the run (d = 44.3 m, then d = 118.3 m): the harness, not the sim, stopped advancing (s14, B2). They are not used as evidence.

**Missing functionality and problems.**

- Species behave alike: hind, stag, calf, fox and hare share the same Alert (an Idle clip at 0.6× rate plus head turn) and Flee (Run clip, straight away). The hare does not freeze and then bolt; the fox does not pause to observe and withdraw cautiously; the stag does not differ from the hind.
- Not modelled: noise from the camera shutter, approach heading (head-on vs flank beyond a view-cone weight), sprinting at an animal, alarm calls, group alarm for mallards (no leader).
- Clips cannot express several wanted behaviours: no head-up/alert pose, drinking, resting, grooming, take-off run. `Drink` reuses `Eat`; `Death` is unused.
- Foot speed matching is incomplete: hare `Run` has a measured ground speed of 0.00 (rate falls back to 1.0 with a 0.2 s cycle); the rate clamp 0.45-2.4 cannot match calf `Run` (needs 2.8×) or hare trot (walk clip at 4.5×); the hare model reported only 2 foot joints.
- Cornering/chasing is not detected; animals simply outrun the player.
- Only the hind cycle is verified; the rest of the roster is unverified (table in s9).

**Source references.** `wildlife/wildlife.cpp:82-89` (sense profiles), `:242-510` (FSM), `perception.cpp:8-43`, `animation.cpp:62-100` (foot speed), `evaluate.cpp:90-96` (ethics).

**Relevant assets.** `assets/models/{RedDeerStag,RedDeerHind,RedDeerCalf,Fox,MountainHare,Heron,Mallard,Ptarmigan}.wlm`; clip names in s9.

**Runtime evidence.** `evidence/audit_s1/log_behaviour_run3.txt`; `log_determinism_run1/2.txt`.

**Recommended implementation** (keep the FSM, make it data-driven). (1) Extract a pure `Brain` (state, stimulus, profile → next state) into `wl_logic` so each species can be unit-tested without GL. (2) Add a `BehaviourProfile` per species: notice/alert/flee distances, alert style (Freeze, Watch, WalkAway, Bolt, Fly), alert hold time, flee distance, recovery time, preferred pace, idle/feed/act weights. (3) Add stimuli: shutter noise radius, sprint-at-animal, approach heading, alarm propagation within herd and flock. (4) Map each reaction to the clips that exist; where none exists, say so in the profile rather than fake it. (5) Fix hare/calf playback-rate mismatches. (6) Source each reaction to a defensible reference (to be gathered in Sprint 2; none is claimed here) and keep the in-game disclaimer that behaviour is a gameplay approximation.

Illustrative targets, **not yet researched**: red deer — graze, raise head, watch, walk off, trot, run if pushed; fox — move along cover, pause and observe, retreat at a trot; hare — hold still then bolt; heron — freeze at the shore then take off; mallard — swim away, fly only if pressed; ptarmigan — sit tight, then fly short.

**Acceptance criteria.** (1) A profile table with one row per species and a unit test per species for approach at walking, crouched and sprinting speed (expected state sequence and distances). (2) A fixed-step, input-isolated scripted test per species that logs state, distance and speed and recovers to Calm within a stated time after retreat. (3) No oscillation between Alert and Flee. (4) Deterministic hash unchanged for an unchanged seed and path. (5) One screenshot per species per state showing the animal in frame. (6) No animal passes through a tree or rock in a 10-minute run (counter).

### REQ5 — Zoom and photograph quality

**Status: PARTIALLY IMPLEMENTED. Genuine 4K capture is not implemented.**

**Current implementation.**

| Stage | What the code does | Evidence |
|---|---|---|
| Normal view | vertical FOV 60° (`game.cpp:314`), TAA, bloom, no DoF | [C] |
| Camera raised | FOV eases to `fovVertical(focal)` over ~0.3 s; mouse sensitivity divided by 60° / FOV | [C] `game.cpp:140,312-314` |
| Sensor | 36 × 24 mm full frame; FOV = 2·atan(12/f) | [T] 50 mm 26.99°, 400 mm 3.44° |
| Lenses | 24-70 f/2.8; 100-400 f/4.5-5.6; 600 f/4 | [C] |
| Magnification vs normal view | tan(30°)/tan(FOV/2): 24 mm 1.2×, 100 mm 4.8×, 400 mm 19.2×, 600 mm 28.9× | computed |
| Viewfinder | renders at window size 1920 × 1080 and masks to 3:2 (1620 × 1080); 48-tap gather DoF from the thin-lens CoC; WB, noise (0.6×) and clip warning | [C] `game.cpp:363-377`, `dof.frag` |
| Autofocus | ray from the AF point + depth probe; proximity test for animals; focus distance drives DoF | [C] `camera_rig.cpp:102-152` |
| Photo | fixed 1800 × 1200 (3:2, 2.16 MP) — constants `kPhotoW/H` in `capture.cpp:17`; RGBA32F accumulation of 24 / 40 / 64 sub-frames; each samples a point on the aperture disc (D = f/N), a time within the shutter, a sub-pixel jitter; shadows refreshed every 8th sub-frame; develop with tonemap, WB, full sensor noise, bloom 0.03, vignette 0.07; TAA and DoF post-effects off | [C] `capture.cpp:36-141` |
| Export | 8-bit RGBA PNG on a detached thread; filename `WILDLENS_NNNN_<species or landscape>.png`; **no camera settings embedded** | [C]/[R] |
| Review | in-memory texture with lens, settings, histogram, focus state, score | [S] 06_photo_review.png |

**Verified functionality.** [T] FOV, EV and CoC/DoF maths. [R] Two captures completed (64 sub-frames) and appeared in review. [S] 600 mm viewfinder: HUD shows 600 mm f/5.6, 1/200, ISO 400, AF-C lock 39.3 m, DoF 1.4 m. [E] `evidence/photos/WILDLENS_0001_RedDeerStag.png`: a sharp stag against softened grass with fur shells, antlers, and plausible depth of field. The design claim that the viewfinder and photo both use the same `fovY` and thin-lens CoC is true by construction ([C]); the two images were not compared numerically.

**Differentiation between normal and camera view.** Strong in field of view (19× at 400 mm, 29× at 600 mm) and in DoF/exposure behaviour. In texture and geometric detail there is no difference: the same assets are used.

**Is the existing animal model detailed enough to benefit from higher resolution?** No, not much:

- Source meshes are 2.0-4.2k triangles (birds 2.0-3.0k). The cooker PN-subdivides mammals two levels at LOD0 (`cook_main.cpp:903`), smoothing silhouettes but adding no new detail; birds are not subdivided.
- Textures are 1024² albedo, 1024² normal, 512² ORM (source JPEGs verified by decoding). A stag is about 2 m long, so one texel is roughly 2-4 mm (estimate). At 600 mm and 40 m, one pixel of a 3840 × 2560 image covers 0.63 mm, so a 4K-class photo would magnify the animal's texture 3-6×; the current 1800 × 1200 photo covers 1.3 mm per pixel (2×).
- Fur shells (16-24 mm) and the terrain/grass add real fine detail, so grass and landscape benefit from more pixels; the animal does not.
- The coat textures are AI-generated and look blotchy up close ([E] photo and [S] viewfinder).

**Hardware limits.** Per pixel the capture path holds about 54 B (HDR, scene copy, resolved, DoF, two TAA histories, depth, AO, bloom) + 16 B (RGBA32F accumulation) + 4 B (final) = 74 B (estimate from formats). 1800×1200 → ~160 MB; 3840×2160 → ~614 MB; 3840×2560 (3:2) → ~728 MB; plus the 851 MB resident estimate gives ~1.5 GB. That fits the 6 GB reference but not an Intel iGPU that reports 1 GB. Time scales with pixels: on this machine 64 sub-frames at 2.16 MP took 20.0, 35.5 and 15.3 s (the game freezes meanwhile), so 9.8 MP would take roughly 1-3 min here (linear extrapolation, unmeasured). Reference-GPU timings are unmeasured.

**Is genuine 4K supported?** No. `kPhotoW/kPhotoH` are compile-time constants (1800 × 1200). 3840 × 2160 is also 16:9, while the simulated sensor is 3:2, so a faithful 4K-class frame is 3840 × 2560 (or 3240 × 2160).

**Missing / problems.** Capture-resolution option; tiled or progressive capture and a progress UI (current capture blocks 15-35 s on Intel); embedded settings; viewfinder rendered at 16:9 and masked (about 16 % of the rendered pixels are masked off; the viewfinder also looks posterised in [E] 05_viewfinder.png); `05b_viewfinder_600mm.png` is framed on grass with the deer cut off; photo roll not persisted.

**Source references.** `photo/capture.cpp:17,36-141,144-179,307-324`, `photo/optics.cpp`, `photo/camera_rig.cpp`, `game/game.cpp:300-379`, `shaders/dof.frag`, `tools/cook/cook_main.cpp:903-915`.

**Recommended implementation / best achievable path (no bigger animal assets assumed).**

1. Make capture size a setting: Standard 1800×1200, High 3000×2000, 4K-class 3840×2560 (3:2) with an optional 3840×2160 crop. Guard by free-memory estimate.
2. Render large frames as tiles (off-axis projection) so peak memory stays near today's ~160 MB, and spread sub-frames across display frames with a progress bar and cancel; this also removes the 15-35 s freeze.
3. Photo-mode quality overrides: force LOD0 and maximum PN level for the subject, 16× anisotropy, mip bias, full fur shells, more shadow-cascade resolution for telephoto.
4. Embed settings in the PNG (tEXt chunks or a sidecar JSON) and persist the roll.
5. Viewfinder at native 3:2, fix framing of the evidence shot, reduce posterisation (separate subject-detail issue from TAA).
6. Content: honest detail needs better hero-animal assets (higher-resolution textures, finer meshes, eye shading). That also resolves the red deer provenance; it needs an asset decision and licence check and is not done in this sprint (no downloads).
7. Do not stretch or sharpen to claim 4K; label modes by actual render resolution.

**Acceptance criteria.** (1) Selecting a mode produces a PNG with exactly that pixel size. (2) Peak VRAM and capture time recorded on the reference GPU and on Intel UHD. (3) A scripted A/B at 600 mm on a hero animal shows more resolved detail in High than Standard (fur/eye region crop with a sharpness metric). (4) The saved PNG reloaded from disk equals the review image (hash) and carries lens, focal, f-number, shutter, ISO, focus distance. (5) The UI thread never blocks more than 250 ms during capture. (6) Existing optics unit tests still pass.

### REQ6 — Reduce unnecessary project folder size

**Status: NOT IMPLEMENTED by design (audit only). No file was deleted.** The full analysis is in s11. In short: the project folder holds **1789.2 MB**; a runtime-only package would need about **190-250 MB**; `assets_src/` (1,263 MB, 71 % of it one 905 MB file) is not needed at runtime; `build/`, `build_tools/` and `cache/` are regenerable; 35.5 MB of byte-identical files exist, 19.6 MB of them inside the runtime `assets/tex`. No unused model or texture was found in `assets/`.

**Acceptance criteria.** (1) A scripted `package-demo` produces a runtime folder under ~260 MB that starts and passes the flow run. (2) No source, manifest, licence record or spec file is removed. (3) The cleanup list in s11 is reviewed and approved by the user before any deletion.

## 8. Biome and Map Audit

| Question | Answer | Evidence |
|---|---|---|
| How many maps/biomes exist? | One (Glen Affric) | [C] one terrain loader; [R] every run |
| Which loads at start-up? | `assets/realworld` + `cache/terrain.bin` (seed 20261108, v14) | [R] log |
| Selectable maps, debug scene switch? | None | [C] main.cpp, game.cpp, hud.cpp read in full |
| Unused biome assets / extra environments packaged? | None found | [C]/[R] 26 of 26 models, 101 of 101 textures referenced |
| Best existing environment? | Glen Affric: loch with reflections, Scots pine, heather moor, haze, rain | [S] 08, 09, 10 |
| Map size | 6,144 m square (37.7 km²); clamp ±2,949 m (34.8 km²) | [R] analysis |
| Walkable / reachable | 93.8 % / 32.5 km² by terrain rule; trees and rocks obstruct locally | [R] |
| Animals | 26: herd 449 m from start; farthest group (ptarmigan) 1,530 m | s7 REQ2 table |
| Recommended playable area | 2.0 km × 2.0 km, x -2000..0, z -400..1600 | s7 REQ2 |

## 9. Wildlife Audit

Clip lists and ground speeds are from the start-up log ([R]); "verified" means exercised in this audit.

| Species (count) | Assets (tris / joints / clips) | Senses: notice / flee m | Idle, normal movement, feed | Alert and flee behaviour | Verified here | Missing |
|---|---|---|---|---|---|---|
| Red deer stag (2) | 4,199 / 25 / Idle, Walk, Trot, Run, Eat, Death | 125 / 50 | Graze (Eat), idle, walk/trot wander, drink at shore (Eat reused); herd leader | Alert = Idle at 0.6× + head turn; flee = Run (8.5 m/s) away, shortest path around trees/water | No | Rut behaviour, distinct reaction from hind, head-up pose |
| Red deer hind (4: 1 leader + 3 followers) | 3,600 / 23 / same | 135 / 55 | same; followers keep offset from leader | same; followers copy leader's flee | **Yes** (run 3): alert 57 m, flee 50 m, alert → standing → grazing within ~26 s of scripted retreat (13 samples) | Herd propagation observed only indirectly; no alarm call |
| Red deer calf (2) | 3,200 / 23 / same | 95 / 38 | follows a hind | same, calf Run needs 2.8× rate (clamped to 2.4×) | No | Foot sliding risk at run |
| Fox (2) | 2,800 / 24 / Idle, Walk, Trot, Run, Eat, Death | 70 / 26 | long wander (170 m), trot, graze (Eat) | Alert generic; flee = Run at 6.2 m/s | No | Pause-observe-withdraw; cautious retreat; hunting action |
| Mountain hare (4) | 2,400 / 22 / Idle, Walk, Run, Eat, Death (no Trot) | 38 / 14 | graze, idle, short walks | Alert generic; flee = Run at 6.8 m/s; Run clip foot speed 0.00 | No | Freeze-then-bolt; trot clip; reliable foot speed |
| Grey heron (2) | 3,000 / 20 / Idle, Walk, Strike, Fly, Death | 75 / 30 | stand 6-16 s, strike (32 %), stalk shallows | Alert generic; flee = take-off 1.2 s → fly 9 m/s → land | No | Take-off run, wading variation; flight not verified |
| Mallard (6) | 2,200 / 19 / Float, Swim, Dabble, Fly, Death | 40 / 15 | float, dabble, swim 14 s legs | flee = take-off → fly → land on water; each bird independent (no flock) | No | Flock behaviour; paddling take-off |
| Ptarmigan (4) | 1,998 / 18 / Idle, Walk, Run, Peck, Fly, Death | 26 / 9 | peck, idle, 16 m wander | sits tight, flies when very close; Run clip unused | No | 1.5 km from start and on the highest ground; rarely reachable |

**Cross-cutting.** Normal-speed reaction to the approaching player (all species): the shared meter. Response to quick approach: player speed enters as noise, 3.2 m/s normalised. Noise: speed only (no shutter, no calls). Return to normal: yes (settle rate 0.05-0.10 per second). Collision: feeler steering over 12 angles at 3 m and 7 m, a 16 m obstacle hash for trees/boulders, separation force between animals; ground contact: terrain height plus pitch/roll from four samples (no foot IK). **None of the collision or contact claims were measured in this audit.**

**Caveat on all non-hind rows.** They describe the code; none was exercised, so every row except the hind's is IMPLEMENTED BUT NOT VERIFIED at best.

## 10. Photography Audit

| Aspect | Normal view | Viewfinder | Captured photograph |
|---|---|---|---|
| Field of view | 60° vertical | `2·atan(12/f)`; 24 mm 53.1°, 70 mm 19.5°, 100 mm 13.7°, 400 mm 3.44°, 600 mm 2.29° | same FOV on a 3:2 frame |
| Render resolution | window (1920×1080) | window, masked to 3:2 (1620×1080) | 1800 × 1200 |
| Lens model | none | thin lens; f/2.8-f/32 per lens limits | thin lens, true aperture-disc sampling |
| Focus and DoF | none | AF/MF distance → CoC gather (48 taps, max 42 px) | per-sub-frame lens shear about the focus plane |
| Exposure | auto-exposure smoothing | manual/A/S with meter; WB; clip warning; noise 0.6× | full noise, WB, histogram, review score |
| Motion | none | handheld sway (braced factor 0.45 when crouched); no motion blur | shutter time sampled across the exposure; sway sampled |
| Anti-aliasing | TAA | TAA | no TAA; 24/40/64 sub-frames with sub-pixel jitter |
| Texture filtering | trilinear, anisotropy 8 for macro textures | same | same; LOD chosen by distance ÷ zoom, so telephoto uses finer LOD |
| Output | screen | screen | 8-bit RGBA PNG; no embedded settings |

**Does focal length modify the correct FOV?** Yes ([T], [C]). **Does the viewfinder render the required detail?** It renders the same assets at 1080p; detail is limited by the assets (s7 REQ5). **Is capture resolution sufficient for 4K?** No (1800 × 1200). **Is the exported photograph the reviewed image?** Yes in content; it does not carry the settings. **Genuine 4K supported?** No. **Is the thin-lens design implemented as documented?** Yes, with a viewfinder gather approximation.

**Observed anomalies.** Both photographs taken in the evidence run were framed on grass: scored "landscape", 100/100 exposure, 0 stars (landscape frames show a misleading 100/100). Capture blocked the game for 20.0 s (flow), 35.5 s and 15.3 s (evidence run); the pre-existing log shows 8.3 s for 24 sub-frames. Quality Low/Medium use 24 sub-frames, High 40 or 64.

## 11. Storage and Cleanup Audit

**Nothing was deleted.** Sizes are measured. Recovery figures are estimates of what a later, user-approved cleanup could recover.

| Folder | Current size | Files | Purpose | Runtime required? | Rebuildable? | Recommendation |
|---|---:|---:|---|---|---|---|
| `assets_src/` | 1263.4 MB | 74 | raw glTF, 905 MB pine scan `.bin`, JPEG layers, DEM/Sentinel TIFFs | **No** (grep confirms) | Yes: `tools/fetch_assets.ps1` + `wl_cook` + `build_realworld.py`; needs network and unchanged upstream URLs | Exclude from demo package; keep in the dev repo or an archive; do not delete yet |
| `assets/` | 186.9 MB | 136 | cooked models, textures, real-world data, manifest | **Yes** | From assets_src via cooker | Retain; dedupe 19.6 MB of identical textures later |
| `build/` | 121.5 MB | 465 | generated VS solution, objects, `Release/` exe, `RelWithDebInfo/` | Only `Release/wildlens.exe` | Yes (needs toolchain; cache path is for another machine) | Delete and regenerate when rebuilding; ship only the exe |
| `build_tools/` | 5.1 MB | 172 | generated tools-only build (`wl_cook`) | No | Yes | Candidate |
| `cache/` | 64.0 MB | 1 | `terrain.bin` (height cache with erosion) | Optional (speeds first start) | Yes, automatically from `assets/realworld` | Regenerable; ship or omit |
| `evidence/` | 150.3 MB | 71 | screenshots, QA images, perf, this audit's runs | No | Partly | Keep until re-captured; known duplicates 13.4 MB; `audit_s1/` is this audit's output |
| `photos/` | 22.9 MB | 4 | player photographs (4 PNGs, 2 identical to `evidence/photos`) | No (output) | No (user data) | User decides |
| `third_party/` | 47.6 MB | 2403 | vendored libraries | No (build only) | Yes (pinned versions from upstream) | Keep; trimming candidates 29.5 MB |
| `shaders/` | 0.1 MB | 28 | GLSL | **Yes** | - | Retain |
| `src/` | 0.3 MB | 43 | C++ sources | Build | - | Retain |
| `tests/` | 0.0 MB | 1 | unit tests | Build | - | Retain |
| `tools/` | 0.1 MB | 4 | cooker, fetch/build scripts | Build | - | Retain |
| `WILDLENS_CLAUDE_SPEC/` | 0.1 MB | 8 | the eight specifications | No | - | Retain |
| root files | 0.1 MB | - | CMake, presets, `wildlens.log` | - | - | Retain (log is regenerated) |
| **Total now** | **1862.3 MB** | | of which `evidence/audit_s1/` 73.0 MB from this audit | | | |
| **Total before this audit** | **1789.2 MB** | | | | | |

**Largest files:** `assets_src/trees/pine_tree_01/pine_tree_01.bin` 904.9 MB; `assets_src/realworld/s2_20240918_TCI.tif` 141.1 MB; `cache/terrain.bin` 64.0 MB; two DEM TIFFs 27.6 + 22.0 MB; `fir_sapling.bin` 20.7 MB; `pine_sapling_small.bin` 17.0 MB; the largest cooked textures are 5.3 MB each (`*_n.wlt`).

**Classification**

1. *Required runtime files — retain:* `assets/` (186.9 MB), `shaders/`, `build/Release/wildlens.exe` (1.4 MB), `assets/manifest.csv`.
2. *Required source/build files — retain:* `src/`, `tests/`, `tools/`, `CMakeLists.txt`, `CMakePresets.json`, `third_party/` (until a release flow exists), `WILDLENS_CLAUDE_SPEC/`, licence records.
3. *Reproducible generated files — cleanup candidates:* `build/` (121.5 MB), `build_tools/` (5.1 MB), `cache/terrain.bin` (64.0 MB), `build/**/*.pdb`, `wildlens.log`.
4. *Unused assets — candidates after reference checks:* `assets/realworld/preview_core.png` (0.7 MB, never loaded); `assets/realworld/info.json` (131 B); `evidence/photos/*` duplicates of `photos/*` (12.2 MB, SHA-256 identical); `evidence/qa/qa_noskin.png` = `qa_stag_bind_other_side.png` (1.2 MB); two stale QA sets. No orphan model or texture exists in `assets/`.
5. *Uncertain — retain until dependencies are established:* `assets_src/` (the only reproducible source for the cooker if upstream links change), `third_party/` extras, `evidence/` originals (the only record of the original machine's results), `photos/`.

**Duplicates (SHA-256, >50 KB):** 24 `.wlt` files in 8 identical groups (pine bark/dead-branch/trunk-c textures ×4; rock-moss sets ×3 for rock A and rock B) = 19.6 MB reclaimable inside `assets/tex` (cooker-level dedupe also saves GPU memory); three identical Poly Haven JPEG pairs in `assets_src` (2.6 MB); two photo pairs (12.2 MB); two QA images (1.2 MB). Total reclaimable by dedupe 35.5 MB.

**Third-party trimming candidates (non-build content):** `glm/doc` 17.3 MB, `miniaudio/{extras 4.2, data 2.7, tests 0.3}` 7.2 MB, `glfw/{deps 2.2, docs 0.5, tests/examples 0.4}` 3.1 MB, `imgui/{examples 1.4, docs 0.7, misc 0.6}` 2.7 MB, `glm/test` 0.8 MB, `meshoptimizer/{demo, js, tools}` 0.9 MB, about 29.5 MB. Trimming changes a vendored, pinned snapshot, so decide this together with the pin manifest.

**Scenarios (estimates):**

| Scenario | Keeps | Approx. size | Saving vs 1789.2 MB |
|---|---|---:|---:|
| Runtime-only demo package | `assets/`, `shaders/`, `wildlens.exe`, licence/credits | 188.3 MB | 1600.9 MB (89 %) |
| Same, with terrain cache | + `cache/terrain.bin` | 252.4 MB | 1536.9 MB (86 %) |
| Developer repo without generated/duplicate files | everything except `build/`, `build_tools/`, `cache/`, duplicates | 1585.2 MB | 204.0 MB (11 %) |
| Developer repo also without `assets_src/` | (re-fetch required) | 321.8 MB | 1467.4 MB (82 %) |

**Statements in ENGINE_ARCHITECTURE s12 checked.** `assets/` holds everything the game needs at runtime: **true** (plus `shaders/` and the exe). `assets_src/` is about 1.3 GB and can be removed for a demo: **true** (1,263 MB; no runtime reference). `cache/terrain.bin` rebuilds automatically: **supported by code, not exercised** here (no deletions). `third_party/` contains vendored dependencies: **true** (47.6 MB).

**Systems that depend on what could be removed.** Removing `assets_src/` blocks re-cooking and `fetch_assets.ps1` only. Removing `cache/` triggers the first-run terrain build. Removing `third_party/` blocks building. Removing `build/` blocks only the existing exe.

## 12. Build and Test Results

| # | Command / scenario | Result | Evidence file |
|---|---|---|---|
| 1 | `build\Release\wl_tests.exe` (repo root) | `1452 checks, 0 failures`, exit 0 | console |
| 2 | `wildlens.exe --auto determinism --out evidence/audit_s1` ×2 | hash `17516360008374149607` both runs; start-up 10.3 s then 5.7 s; 26 animals; VRAM estimate 851 MB | `log_determinism_run1/2.txt` |
| 3 | `--auto flow` | menu(0) → field(1) → pause(4) → journal(3) → summary(5) → resize 1100×640 → resize 1600×900 → restart(1); exit 0; one photo took 20,047 ms | `log_flow.txt`, `flow/*.png` |
| 4 | `--auto evidence` | 11 screenshots; 2 photos at 400/600 mm in 35,459 / 15,261 ms; no animal visible in the inspected 02, 03, 04, 07 and 05b (05 not inspected) | `log_evidence.txt`, `shots/*.png` |
| 5 | `--auto behaviour` 1920×1080 (run 1) | readings froze at d = 44.3 m for the rest of the run | `log_behaviour.txt` |
| 6 | `--auto behaviour --res 960 540` (run 2) | readings froze at d = 118.3 m | `log_behaviour_lowres.txt` |
| 7 | `--auto behaviour --res 1280 720` (run 3) | complete grazing → alert → flee → recover cycle (s7 REQ4) | `log_behaviour_run3.txt` |
| 8 | `--auto animqa` | 4 frames saved; the 2 inspected (`qa_stag_pose`, `qa_stag_bind_behind`) show no stag at 4.5-5.5 m | `animqa/*.png` |
| 9 | `--perf 25` at 1920×1080 High | 138 frames; GPU p50 138.4 ms, p95 200.1 ms; shadow 98.7, opaque 66.5, prepass 26.1, SSAO 5.9, post 8.0, reflection 6.5, water 1.5 ms; 351 draws, 84,346 instances, 39,980 trees, 21.6 M triangles, texture 698 MB; reported frame ms are clamped to 100 by the game's dt cap, so true frame time is about 140-200 ms (5-7 fps) | `perf_1920x1080.txt`, `log_perf.txt` |
| 10 | Source configure/compile/link | **not run** (no toolchain) | - |
| 11 | Fault injection (missing assets/shader errors), fullscreen, F3 overlay, Debug build | **not run** | - |

Previous measurement for comparison, hardware unrecorded (`evidence/perf_1920x1080.txt`, 2026-11-08): 76.8 fps mean, GPU p50 9.54 ms, same scene and path. The 14.5× GPU difference means the original run was on a much faster GPU than this one.

## 13. Screenshots and Evidence

All images are genuine output of the running game. Nothing was edited. Paths relative to the repo root.

| Evidence | What it shows | Notes |
|---|---|---|
| `evidence/audit_s1/flow/flow_menu.png`, `flow_field_hud.png`, `flow_pause.png`, `flow_journal.png`, `flow_summary.png`, `flow_resized_small.png`, `flow_restart_after_resize.png` | whole UI flow on this machine | HUD shows the compass tape only; a deer-like animal is visible at the left edge in the HUD frame |
| `evidence/audit_s1/shots/01_establishing.png`, `08_loch_reflection.png`, `09_misty_dawn.png`, `10_overcast_rain.png` | landscape, water, dawn, rain | good; reproduces the original look |
| `evidence/audit_s1/shots/02, 03, 04, 07` | intended animal shots | **no animal in frame** (s14 B1) |
| `evidence/audit_s1/shots/05b_viewfinder_600mm.png`, `06_photo_review.png` | 600 mm viewfinder HUD and review screen | the subject is grass |
| `evidence/audit_s1/animqa/*.png` | stag at 4.5-5.5 m | two of four frames inspected: no stag visible |
| `evidence/audit_s1/run3/qa_herd_fleeing.png` | end of approach | no animal visible at ~99 m |
| `evidence/audit_s1/*.txt`, `perf_1920x1080.txt` | logs and measurements | |
| `evidence/01_establishing.png` … `10_overcast_rain.png`, `evidence/photos/*`, `evidence/flow/*` | original evidence | hardware unknown; `05b` framed on grass; `03` shows the stag; `photos/0001_RedDeerStag.png` is a good capture |
| `evidence/qa/*` | original QA images | **stale**: older renderer look; `qa_herd_fleeing.png` shows no animal |

## 14. Known Problems and Blockers

Priority: P0 prevents the intended experience; P1 degrades it; P2 polish/hygiene.

| ID | P | Problem | Evidence | Next step |
|---|---|---|---|---|
| B1 | P0 | **Animals did not appear in any close-range scripted screenshot that was inspected on this Intel UHD machine** (evidence 02, 03, 04, 07 and animqa `qa_stag_pose`, `qa_stag_bind_behind`; the other two animqa frames and 05 were not inspected), even though evidence 03 shows the same hillside and trees as the original 03 frame, which has a stag at its centre. A distant animal is visible in `flow_field_hud.png`, so animals do render in normal play at range. Not isolated. Hypotheses: depth-prepass vs main-pass depth-equal mismatch on Intel for LOD0 skinned meshes; an LOD0/PN-mesh path failing on this driver; a state difference in scripted mode (`freezeWildlifePerception`). | s13 | Diagnostic run: draw animals with `GL_GEQUAL`, log draw counts per pass, test on an NVIDIA GPU and with `freeze` off |
| B2 | P1 | Scripted harness is not reproducible: real mouse and keyboard still reach the window (mouse captured, `focused` keys read); script steps use wall-clock time while the simulation uses a clamped dt (≤ 0.1 s); runs 1 and 2 froze at different points, run 3 completed | s12 | Ignore physical input under `--auto`; step the harness on simulation time; log `screen` each step |
| B3 | P0 | Performance on the user's hardware: 5-7 fps at 1080p High on Intel UHD (GPU 138 ms median); shadows alone 99 ms; simulation runs slower than real time below 10 fps | s12 | Low-end preset (fewer cascades, 720p scale, reduced instances); REQ2 reduces start-up and instance load |
| B4 | P0 | No way to find animals (REQ3) | s7 | Navigation sprint |
| B5 | P0 | Map 9× larger than the content (REQ2) | s7 | Compact reserve |
| B6 | P1 | Species behave alike; hare Run foot speed 0.00; calf run rate clamp | s7 REQ4 | Behaviour profiles |
| B7 | P1 | Photo capture freezes 15-35 s; 1800×1200 only; no embedded metadata; animals capped by 1K textures / 2-4k tris | s7 REQ5 | Tiled progressive capture; asset plan |
| B8 | P1 | Licensing: red deer `demo-only` yet mandatory; no THIRD_PARTY/credits; no gate | s6.3 | Gate + credits; clear or replace the deer |
| B9 | P1 | Build not reproducible here (no toolchain; build cache bound to another path); no version control | s4 | Toolchain, fresh build dir, `git init` |
| B10 | P2 | Evidence hygiene: stale `evidence/qa`, mis-framed 05b, "fleeing" image without animals, duplicate photos | s13 | Re-capture and prune |
| B11 | P2 | Landscape frames show "100 / 100"; `lensKit` unused; stale `manifest.json` references; `info.json` leftovers; faint 15 px control legend; vague start hint | s6.1 | Small fixes |
| B12 | P2 | Not yet verified: audio output, MF/AF-point cycling, lens-key switching, wind motion, shadow stability, collision violations | s6.1 | QA pass |

## 15. Prioritized Development Backlog

Dependency order. Reusable systems named per item.

| ID | P | Item | Reuse | Depends on | Acceptance criteria | Test |
|---|---|---|---|---|---|---|
| S2-01 | P0 | Diagnose why animals are invisible in close-range scripted shots; fix | renderer animal passes, `animqa` | none | stag visible at 4.5 m in `animqa`; same frame on Intel and NVIDIA | scripted screenshot + pixel-difference mask |
| S2-02 | P0 | Make `--auto` input-isolated and sim-time driven; per-step state log | `main.cpp` Step runner | none | 3 consecutive `behaviour` runs give identical logs | diff the logs |
| S2-03 | P0 | Compact reserve (2 × 2 km): boundary, re-anchored spawns, scatter limits | `World`, `spawnAll`, clamp | S2-02 | all anchors in bounds; timed route; instance and start-up numbers | unit test + route script |
| S2-04 | P0 | Navigation v1: minimap, full map `M`, player arrow, tracked-objective marker, distance, compass diamond | `drawCompass`, `Animal::pos`, `core_color.png` | S2-03 | REQ3 criteria 1-6 | projection unit test + marker-follow script |
| S2-05 | P1 | Behaviour profiles + pure `Brain` + tests; red deer, hare, fox first | `perception.*`, `updateAnimal` | S2-02 | REQ4 criteria 1-4 | per-species scripted tests |
| S2-06 | P1 | Low-end quality preset and 720p render scale for iGPUs | `opt.quality`, `Targets` | none | ≥ 30 fps at 1080p window on Intel UHD or a documented limit | `--perf` |
| S3-01 | P1 | Tiled/progressive capture; capture-size setting; PNG metadata; roll persistence | `PhotoCapture`, `Photo` | S2-06 | REQ5 criteria 1, 2, 4, 5 | size/hash/metadata test, memory log |
| S3-02 | P1 | Photo-mode overrides (LOD0, anisotropy, shell fur), viewfinder at native 3:2 | `drawFur`, `Targets` | S3-01 | REQ5 criterion 3 | A/B crop + metric |
| S3-03 | P1 | Hero-animal asset decision (detail + licence), eye shading | `cookModel`, `fur.frag` | user decision | clear provenance; texel density target | texture report |
| S3-04 | P1 | Behaviour for remaining species (heron, mallard flock, ptarmigan), foot-speed fixes | S2-05 | S2-05 | REQ4 criteria 1-6 | scripted tests |
| S4-01 | P1 | Licence gate, credits screen, manifest extension, THIRD_PARTY | `loadManifest` | S3-03 | demo-only assets blocked in a release flag | manifest test |
| S4-02 | P2 | Packaging script (no deletion), dedupe cooker, optional third_party trim | `tools/` | S2-03 | runtime package < ~260 MB passes flow run | flow run on package |
| S4-03 | P2 | Toolchain, clean build, `git init`, pin manifest | `CMakePresets.json` | none | clean build and 1452 tests on a fresh clone | CI-style script |
| S4-04 | P2 | QA debt: audio, MF, wind, shadows, collisions, evidence re-capture, small fixes | s14 B10-B12 | S2-01 | checklist complete | QA run |

## 16. Recommended Sprint 2 Scope

Do these first, in order, and stop there:

1. **S2-01 and S2-02**: fix or explain the missing animals in close-up scripted shots, and make the test harness reproducible. Every later claim about animals, behaviour or photo quality depends on seeing animals in frame.
2. **S2-03**: the 2 × 2 km reserve (boundary, spawn re-anchoring, scatter limits). Smallest data change first.
3. **S2-04**: navigation v1 (minimap, map, tracked marker, distance).
4. **S2-05**: behaviour profiles and the pure `Brain` with tests for red deer, hare and fox.
5. **S2-06**: a low-end preset, since the user's hardware is an Intel iGPU.

**Defer to Sprint 3:** high-resolution tiled capture, photo-mode overrides, hero-asset replacement. **Defer to Sprint 4:** packaging, licence gate, clean-up deletions.

**Decisions needed from the user before Sprint 2:** (1) confirm the reserve size (2.0 × 2.0 km recommended; 1.5 × 1.5 km and 2.0 × 2.4 km are alternatives); (2) are the three weather/time presets acceptable under "one environment"; (3) demo-only or public release (decides whether the red deer must be replaced); (4) install Visual Studio Build Tools and CMake on this machine so changes can be compiled and tested.

