# WILDLENS — CLAUDE.md (the one project document)

> This file replaces every earlier Markdown/text document of the project (the eight `WILDLENS_CLAUDE_SPEC\*.md` files, the sprint, overnight, safari, daylight, size and checkpoint reports, `evidence\EVIDENCE_INDEX.md`, `tools\zebra\README.md`). Part I is the working guide and the current state. Part II reproduces the eight specification files **verbatim**. Part III is the evidence index, verbatim. The originals are in `D:\wl_archive\cleanup2\` (hashes in `cleanup2_manifest.csv`). Do not add further Markdown files; update this one.
> Files that are **not** folded in on purpose, because code or the licences need them: `assets\audio\CREDITS.md`, `assets\models\CREDITS.md` (read by `wl_tests.exe`; attribution required by CC BY), `assets_src\animals\sources\AfricanElephantBull_README.md` and `assets_src\animals\zebra\sources\LM392_CREDIT.txt` (source licence and credit), `assets_src\EXTERNAL_SOURCES.txt` (read by the cooker), `assets_src\animals\zebra\Zebra_rig.txt`, `third_party\**\LICENSE*`.
> Last updated 2026-12-31 (final cleanup and viva-ready layout: `src/animals/`, `src/vegetation/`, `src/camera/`, `src/assets/`, `src/game/`, `src/world/` — section 11).

---------------------------------------------------------------------------------------------------------------------------------------------

# PART I — WORKING GUIDE AND CURRENT STATE

## 1. What WILDLENS is, and where it stands

A wildlife-photography simulator (C++20, OpenGL 4.5 core, Windows). The player walks a 2 km × 2 km Scottish-style reserve, finds animals, approaches without alarming them, operates a physically modelled camera (thin-lens depth of field, exposure triangle, interchangeable lenses), shoots, and reviews the result.

| Area | State on 2026-11-17 |
|---|---|
| Species (10 playable animals) | Red deer stag, hind, calf; fox; mountain hare; grey heron; mallard flock; ptarmigan; **African elephant** (CC BY 4.0 model, 107-joint rig, 85.7k-triangle LOD0); **plains zebra** (built from a CC BY 2.0 museum photograph, 23-joint rig). **The lion was removed completely** (code, spawn, profile, objective, marker, journal entry, audio, model, textures; list in `lion_removal_manifest.csv`). |
| Camera | **No autofocus, no target lock, no tracking.** `F` = one-shot focus: measures the depth under the centre reticle once, the lens pulls there and stays until `F` or the focus-ring keys (`,` `.`) change it. Zoom (wheel, `Q`/`E`) never refocuses. Photographs and the raised viewfinder are **not sharpened**. |
| Photographs | 1800×1200, 3000×2000, 3840×2560 (`R` cycles). Lens-jittered sub-frame accumulation, tiled rendering, no upscaling. |
| Environment | Fixed daylight (no time of day), weather separate. |
| Movement | Walk 2.5 m/s, sprint (Shift+W) 6.5 m/s, crouch slower and quieter; shorter animal detection distances. |
| Audio | 30 clips (proximity wildlife calls, ambient), global mute `K`. |
| Unit tests | `wl_tests.exe`: **7,748 checks, 0 failures** (final tree). |
| Full regression | `tools\run_safari_regression.ps1 -IncludePhotoTest -CheckArchive` on the **release exe** (`build_release_gcc\wildlens.exe`, SHA-256 `A95CC58A…8DAC`, the exe inside the ZIP): **41 of 41 PASS**, 2026-11-17 22:10–23:13 (`evidence\release_check\regression\summary.txt`). The earlier run in `evidence\wildlife_focus\regression_final\` is **not** a valid result: its later stages died seconds after start-up while clean-up 2 was moving files (section 10). |
| Not verified | No person has played it (the packaged build was driven once with synthesized Windows key and mouse events: section 10); MSVC build (`cmake --preset vs2022`) never run for this source; one GPU only (Intel UHD 30.0.101.3111); 30 fps on Extra Low is not a reliable claim (about 41 fps in one session, about 24 fps in another; the machine drifts ±30 %). |

### Honest limits of the new models (read before judging them)
* **Zebra:** the body is an inflated silhouette of one museum photograph (Poisson inflation, legs and ears duplicated left and right, coat texture projected; the far side is a mirror of the near side). Detail is excellent from the side and three-quarter views and flat from straight ahead. A better zebra needs a real 3D source or a hosted image-to-3D service; an upload of the photograph to such a service was **declined by the permission system** and was not attempted again — ask the owner before sending data to a third party.
* **Elephant:** one bull model, scaled at run time for the cow and the calf; clips renamed, the Attack clip dropped.
* No human play-test; the look and feel of the controls is verified only by scripted scenarios.

## 2. Build, run, test (all commands from the project root `D:\WILDLENS_OPTIMAL_CLAUDE_SPEC`)

* **Toolchain:** portable GCC 16.2.0 (w64devkit, MinGW-w64), CMake and Ninja in `D:\wl_toolchain` (outside the project; no MSVC, no installer, no admin rights). MSVC files (`CMakePresets.json`, `build\`, `build_tools\`) exist but were last used for the original shipped build.
* **Build:** `powershell -File tools\build_mingw.ps1 -BuildDir D:\wl_build\mybuild` (about 200 s clean). Output `wildlens.exe`, `wl_tests.exe`, `wl_cook.exe`. Libraries: GLFW, GLAD, GLM, Dear ImGui, miniaudio, stb, cgltf, meshoptimizer (all vendored in `third_party\`, only docs/examples/tests were trimmed).
* **Unit tests:** `D:\wl_build\mybuild\wl_tests.exe` (run from the project root: they read `assets\`). Expect **7,748 checks, 0 failures** (they include real checks on the cooked models: triangle counts, rigs, skin weights, texture sizes, metres, lion removal, focus model).
* **Play:** `build_release_gcc\wildlens.exe` or the portable ZIP `D:\WILDLENS_release\WILDLENS_2026-11-17.zip` (section 10) is the current release. Before it: `build_wildlife_focus_gcc\wildlens.exe` (the previous shipped build: GCC, not MSVC; the file of the interrupted 19:03 regression; SHA-256 `FFF1CBAA70795BA416143DFE764B947E1CDDA18691690293D613597AC6473199`, `wl_tests.exe` `830839E1…5E81`, `wl_cook.exe` `1847BDB3…A763` in `SHA256.txt`; `build_safari_gcc\` is the previous release, still with the lion, kept for rollback) or your own build, e.g. `wildlens.exe --extra-low`. Flags: `--res W H`, `--quality 0|1|2`, `--extra-low`, `--render-scale s`, `--photo-res 0|1|2`, `--fullscreen`, `--seed n`, `--perf`, `--auto <scenario> --out <dir>` (scripted, input-isolated; **never run the game without `--auto` in an unattended session**).
* **Scenarios** (`--auto name`): species, birds, mammals, navverify, phototest, route, tracking, evidence, flow, behaviour, navshots, reservetour, qualitycompare, determinism, animqa, daylight, safari/safarispecies/safarimammals/saferoute, movetest, navtest, audiotest, controlsui, flockflush, **focustest**, **wildlifeshots**, **zebrapose**.
* **Regressions:** `tools\run_safari_regression.ps1 [-IncludePhotoTest] [-CheckArchive] [-Exe ...] [-Out ...]` (current; 40 checks, about 50 min with the photography test), older ones `run_daylight_regression.ps1`, `run_sprint3_regression.ps1`, `run_sprint2_regression.ps1`. Single scenario: `tools\run_overnight_scenario.ps1 -Scenario <name> -Out <dir>`. Performance: `tools\run_perf_compare.ps1 -Out <dir> -ExeA <a> -ExeB <b> -Presets extralow,low -Rounds 2`; A/B switches `tools\run_perf_ab.ps1`. Image diff: `tools\compare_images.ps1`. Size audit: `tools\size_audit.ps1`, `inventory_project.ps1`.
* **Recook** (`wl_cook.exe assets_src <scratch> [stage]`): deterministic, but it does **not** reproduce the shipped `assets\` byte for byte; cook into a scratch folder and compare before replacing anything under `assets\`. The cooker reads large source scans from `D:\wl_archive\WILDLENS_assets_src` (see `assets_src\EXTERNAL_SOURCES.txt`; `tools\archive_source.ps1 -Verify|-Restore`).
* **Zebra pipeline:** `tools\zebra\make_zebra.ps1` (Python with numpy, scipy, pillow, opencv-python-headless; work folder `build_zebra_work\` or `WL_ZEBRA_WORK`): `prepare_photo.py` cleans the photograph and finds the silhouette; `zebra_mesh.py` splits torso/legs/ears and inflates them (Poisson inflation, thickness ∝ √u); `finish_zebra.py` places legs and ears left and right, computes skin weights for the 23-joint skeleton, retouches the photograph into the colour map and writes what the cooker reads; deterministic. Source photograph: "Equus burchelli" (LM392), Auckland Museum Collections, CC BY 2.0.
* **Elephant:** `tools\fetch_assets.ps1` fetches the CC BY 4.0 model (AnimalAnimator.com); cooked by the `elephant` stage of `tools\cook\cook_main.cpp` (`safari_models.inl` holds the procedural zebra clips and rules). Audio: `tools\audio\cook_audio.py` builds the clips from the sources listed in `assets\audio\clips.csv`.
* `wildlens.log` in the project root is the **owner's** log and is rewritten by every run; the regression scripts restore it from `backup_pre_sprint2\wildlens.log`. Do not delete that backup.

## 3. Controls (`src\core\bindings.cpp`; the in-game panel is `H`/`F1`)

| Action | Key |
|---|---|
| Walk / strafe | W A S D |
| Sprint (hold with W; not while crouching or with the camera raised) | Left Shift |
| Crouch (slower, quieter, steadier camera) | Left Ctrl or C |
| Raise / lower camera (look through the viewfinder) | Right mouse button |
| Shutter | Left mouse button (the shutter does **not** focus) |
| **Focus (one-shot, on the reticle)** | **F** (camera raised) |
| Focus ring near / far (fine) | `,` / `.` |
| Zoom in / out | Mouse wheel, E / Q |
| Change lens | L |
| Shutter speed faster / slower | Up / Down |
| Aperture narrower / wider | Right / Left |
| ISO up / down | Page Up / Page Down |
| Exposure compensation | `=` / `-` |
| White balance | `]` / `[` |
| Exposure mode cycle | X |
| Clip warning | Z |
| Photo size | R |
| Review last photographs | Tab |
| Journal | J |
| Map / minimap mode / track next / nearest animal list | M / N / T / G |
| Mute all audio | K |
| Controls panel | H or F1 |
| Pause / debug overlay / end expedition | Esc / F3 / F10 |

Removed in the focus change: continuous and single autofocus, the nine AF points, AF-mode and AF-point keys (V, B), half-press focus, subject lock, tracking.

## 4. Architecture (reorganised layout: `docs\ARCHITECTURE.md`; historical details in Part II, `ENGINE_ARCHITECTURE.md`)

`src\animals` (`shared\` simulation/animation/behaviour/perception + species profiles in `deer\`, `elephant\`, `zebra\`, `birds\`, `other_species\`) · `src\assets` (`.wlm`/`.wlt` formats, manifest, GPU cache) · `src\audio` (miniaudio, proximity, calls) · `src\camera` (`rig\camera_rig.{hpp,cpp}`, `optics\optics.{hpp,cpp}`, `photography\` capture/evaluate/png_meta/stb_write_decl) · `src\core` (platform, input bindings, log) · `src\game` (`game.{hpp,cpp}`, `rng_scatter.{hpp,cpp}`, `scenarios\` `.inl` scripts) · `src\player` (`movement\gaits.hpp`, `navigation\` mapview/pathfind/nearby) · `src\rendering` (`gl.{hpp,cpp}`, `renderer\`, `post_processing\post.cpp`) · `src\ui` (`hud\hud.cpp`, `navigation\nav_ui.cpp`, `controls\`) · `src\vegetation` (`vegetation.cpp`) · `src\world` (`world.{hpp,cpp}`, `reserve.{hpp,cpp}`, `terrain\`, `sky\`, `weather\environment.cpp`) · `src\main.cpp` · `tests\tests.cpp` · `tools\cook` (cooker) · `shaders\` (GLSL 4.50).

### Camera and focus model
* `FocusState {Idle, Hunting, Locked, Failed}`; `kReticleUv = (.5, .5)`. `focusOnce(measuredM)` fails if the depth is not finite/under 5,000 m or nearer than the lens's minimum focus distance (×0.98); otherwise the focus pulls in dioptre space with a smooth-step ease (0.15–1.2 s) and becomes Locked. The depth is the **median of a 5×5 patch** read back asynchronously (PBO) from the depth buffer. Looking away or zooming does not change the focus; lowering the camera sets Idle but keeps the focused distance. `F` on the sky fails and leaves the focus unchanged.
* Depth of field is optical: thin-lens CoC (`cocMm`, `depthOfField`), a live DoF pass in the viewfinder (max CoC 42 px) and lens-jittered sub-frame accumulation in photographs, so blur follows aperture, focal length and focus distance. No unsharp mask in the composite for the raised viewfinder or photographs.
* Measured (scripted `focustest`, real renders): F focused at 39.92 m for a stag whose head was 40.17 m away (error ≤ max(1 m, 4 %)); the stag is about 5× sharper (Laplacian variance, central ROI) when focused on than when focused far or near; same-instant detail at 3000×2000 is ×0.94 and at 3840×2560 ×0.92 of 1800×1200 (no fake upscaling); stable focus through looking away and zoom; F on near, far and sky behaves as specified.

## 5. Assets and licences (full table: `assets\manifest.csv`; credits: the two `CREDITS.md`)

* **Runtime** (`assets\`, 228 MB): `models\*.wlm` (29 files: animals, trees, rocks), `tex\*.wlt` (108 files, 171 MB: terrain, tree bark/needles, `Elephant_*`, `Zebra_skin_*`), `audio\*.wav` (30) + `clips.csv`, `realworld\` (terrain data), `manifest.csv`; `cache\terrain.bin` (64 MB generated terrain cache, runtime); `shaders\`.
* **Licences:** red deer, fox, heron, mallard, ptarmigan, hare: Terra authors, MIT + Tripo plan output, status **demo-only** for the red deer (not individually listed upstream); pine/rock scans: CC0 (decimation MIT); terrain: Copernicus DEM / Sentinel (free with attribution); **elephant: CC BY 4.0, "African Elephant Bull 3D model by AnimalAnimator.com", changes: cooked to the game format, textures resampled 4096/2048, clips renamed, Attack clip dropped, scaled at run time**; **zebra: CC BY 2.0, "Equus burchelli (LM392)" by Auckland Museum Collections, changes: silhouette inflated into 3D, plinth/label/tape removed, coat used as colour map, rigged and animated**; audio: CC0, CC BY 2.5/3.0/4.0, CC BY-SA 3.0/4.0, one original stylised clip (see `assets\audio\CREDITS.md`). In-game credits are in the journal (`src\game\hud.cpp`).
* **Source assets** (`assets_src\`, 395 MB: `realworld` 191, `terrain` 98, `trees` 54, `animals` 37, `nature` 10, `audio` 5) are cooker input and must stay. Cooked sizes: elephant LODs 85,704 / 29,994 / 10,284 triangles, zebra 70,528 / 16,162 / 4,408.

## 6. Rules to keep

1. Do not modify `assets\`, `cache\`, `photos\` (owner's photographs), `wildlens.log` (original: `backup_pre_sprint2\wildlens.log`) or `build\Release` except on purpose; verify with hashes (`cleanup2_manifest.csv`, `D:\wl_archive\cleanup2\inventory_before.csv`).
2. A feature is done only when it builds, runs in the real application, was exercised in its scenario and has a screenshot or a measured number. Never describe a planned feature as implemented; separate implemented-and-verified / implemented-not-verified / approximation / deferred / blocked.
3. Never send project data (photographs, models, the user's identity) to a third-party service without the owner's explicit approval; do not circumvent a denied permission.
4. Do not run the game without `--auto` unattended; scenario runs overwrite `wildlens.log` (restore it).
5. Keep deterministic seeds; keep tests and the regression script in step with the code.

## 7. Windows and tooling pitfalls (learned the hard way)
* A running `wildlens.exe` is locked: build to a fresh folder and run frozen copies (`D:\wl_build\focus_final2` is the final tested build, `wildlens.exe` SHA-256 begins `FFF1CBAA…3199`).
* `near` / `far` are Windows macros: never name variables that way. Source files have CRLF line endings (multi-line edit anchors fail; use single-line edits). `python -I` ignores `PYTHONIOENCODING` (use `-X utf8`). Do not name a cgltf-related parameter `opt`.
* Unit-test thresholds that tripped: clip counts are 27–30 per species, frame counts ≥ 10 in the animation QA.

## 8. History digest (originals archived; every number below was measured, not estimated)

| When | Work | Result |
|---|---|---|
| 2026-11-14/15 | **Sprint 1** audit (`sprint1.md`, 128 KB: traceability matrix of every specification requirement) | architecture, build and runtime data documented; defects found |
| 2026-11-15 | **Sprint 2**: animals invisible at close range fixed (joint indices were read as integers by the vertex shader; fetched as floats), deterministic scripted tests, 2 km × 2 km reserve, navigation, species behaviour, Intel UHD performance | 11/11 checks |
| 2026-11-15 | **Overnight / Sprint 2.1 + 3**: high-resolution capture (1800×1200 7.5–9 s, 3000×2000 94–96 s, 3840×2560 145–149 s at 24 samples), heron, mallard flock, ptarmigan, frame-fence CPU/GPU overlap (−27 %), Extra Low preset | 16/16 regression; 1,934 unit checks |
| 2026-11-15 | **Daylight-only and slimming**: fixed daylight, weather presets decoupled; project 2,828.6 MiB → 1,703.1 MiB (−39.8 %); 1,781 files archived, 358 removed | 28/28 regression; 1,981 unit checks; GCC build SUCCESS |
| 2026-11-17 | **Safari sprint repair**: compile error (`landApproach` capture), `flockflush`, elephant alert, regression-script counting bug, stale build | 39/40 regression (the one FAIL a script bug), 7,705 unit checks |
| 2026-11-17 | **Wildlife and focus refinement**: lion removed, elephant and zebra replaced, autofocus removed, `F` manual focus, no sharpening | 7,748 unit checks, 0 failures; focustest numbers in §4; full regression 29 PASS / 12 FAIL (§1) |
| 2026-11-17 | **Clean-up 2** (this file's creation) | §9 |

Speed (same session, 1920×1080, 20 s scripted walk, `run_perf_compare.ps1`): Extra Low (960×528) 41.4 fps (daylight build) vs 41.1 fps (safari build); Low (1280×703) 30.2 vs 30.1; the safari additions cost nothing measurable. Medium and High were not measured after the safari sprint. The performance of the heavier elephant/zebra LODs was not re-measured at the time of writing.

Older details worth knowing: the owner's `wildlens.log` is restored after runs; the mallard flock cannot be flushed on foot any more (the nearest legal standing place is 42 m away, flee radius 16.5 m; `flockflush` moves the flock inward to test the take-off: 6/6 ducks flush, first after 1.3 s); a loose check in `movetest` tests `groundHeight < .5f` where its label says −0.5 m; `WIN32_LEAN_AND_MEAN redefined` and `_CRT_SECURE_NO_WARNINGS redefined` are harmless warnings; a stray test photograph `photos\WILDLENS_0001_landscape_2.png` is the owner's folder and was left.

## 9. Clean-up 2 (2026-11-17): what changed in the project folder

See `cleanup2_manifest.csv` (one row per moved or deleted file: path, action, bytes, SHA-256, destination, reason). The archive is `D:\wl_archive\cleanup2\` with the same relative layout; **to roll back, move a file from there back to the same relative path** (the hashes in the manifest verify it). The full pre-clean-up inventory with SHA-256 of every file is `D:\wl_archive\cleanup2\inventory_before.csv`. The earlier clean-up (2026-11-15) is recorded in `cleanup_manifest.csv`; `D:\wl_archive` also holds its archive.
**Measured result** (the output of the regression that was still running, `evidence\wildlife_focus\regression_final`, is excluded from both sides): **3,033.6 MiB in 3,586 files → 1,102.9 MiB in 2,514 files = −1,930.7 MiB (−63.6 %)**. Of that, **1,638.0 MiB (874 files) were moved** to `D:\wl_archive\cleanup2` — the same physical drive, so this reduces the project folder but frees no disk space until the archive is copied elsewhere or deleted — and **293.3 MiB (197 files) were deleted** (byte-identical duplicate screenshots whose twin is in the archive, hash-checked), plus 3 `__pycache__` files and 276 empty folders. **Integrity check** (`inventory_before.csv` against `inventory_after.csv`, SHA-256 of every file): 2,512 files unchanged, 874 moved with the destination present, 197 duplicates deleted, 40 files of the running regression excluded, **0 changed, 0 vanished without a record**; `src`, `tests`, `tools`, `shaders`, `assets`, `assets_src`, `cache`, `third_party`, `photos` are byte-identical to before. **Build check on the cleaned tree** (`tools\build_mingw.ps1 -BuildDir D:\wl_build\cleanup_verify`, fresh folder, 109 of 109 steps, exit 0): the new `wildlens.exe` is **byte-identical** to the shipped `build_wildlife_focus_gcc\wildlens.exe` (SHA-256 `FFF1CBAA…3199`), and `wl_tests.exe` prints **7,748 checks, 0 failures** (`evidence\cleanup2\unit_tests.txt`, `integrity_summary.txt`). The full regression (section 1) ran on the same source and assets, byte-identical before and after the clean-up; its result (29 PASS, 12 FAIL, causes in section 1) is in `evidence\wildlife_focus\regression_final\summary.txt`; the clean-up did not cause it as far as is known (source, assets and shaders are byte-identical, and the first 20 stages ran during and after the clean-up and passed), but the failed stages have not been re-run.
**Mistake made and repaired during the clean-up:** the first run of the clean-up script used the wildcard `evidence\*.png`, which in PowerShell also matched `evidence\wildlife_focus\...` (the newest evidence and the files the running regression had just written). 131 files of it were moved or deleted as duplicates for about three minutes; all were put back (moves reversed, deleted duplicates re-created from their byte-identical twin), hash-verified, and their manifest rows say `RESTORED`. The regression had already evaluated the stages whose pictures were involved.
Moved to the archive: obsolete builds `build_sprint2_gcc`, `build_sprint3_gcc`; old source backups `backup_overnight_start`, `backup_pre_daylight`, `backup_pre_safari`; the screenshots (PNG) of the completed sprints in `evidence\` (their logs, summaries and csv files stay); the documents consolidated here. Deleted outright, each with a verified byte-identical twin: duplicate screenshots; Python `__pycache__`; empty folders. Kept untouched: `src`, `tests`, `tools`, `shaders`, `assets`, `assets_src`, `cache`, `third_party`, `photos`, `wildlens.log`, `build`, `build_tools`, `build_daylight_slim_gcc` (baseline of the regression script), `build_safari_gcc` (previous release), `build_zebra_work` (default work folder of `tools\zebra`), `backup_pre_sprint2` (owner's log), `backup_pre_wildlife_focus` (source before this sprint), `evidence\wildlife_focus` (latest evidence; the final regression writes there).
No source code was removed: unused-code removal was not attempted because no reference check could be completed in the time available (nothing was assumed unused).

## 10. Release build, start-up fix and portable ZIP (2026-11-17, 21:35–23:15)

**Start-up "unresponsive": cause and fix.** (1) `Game::init` loads for 8–10 s on the Intel UHD (terrain 1.8 s; renderer with shader compilation, trees and textures 5–6.5 s; wildlife 0.4 s; map 1.1 s) without handling a single window message, so Windows marked the window "Not Responding" after 5 s and offered to close it. Fix: `Platform::loadingFrame` (a progress bar drawn with `glClear` only, the stage in the title bar, `glfwPollEvents`) between the stages, plus a throttled `loadingPulse()` (every 200 ms, start-up only) in every texture and model load (`assets.cpp`) and around every shader compile and link (`gl.cpp`). Measured on the extracted package: **0 of 30 "Responding" samples false** over an 11 s load (before: blocked for ~10 s). (2) The exe was a console program: double-clicking opened a console, and a click in it (QuickEdit) suspends the next log write, freezing the game. It is now a Windows GUI program (`WIN32_EXECUTABLE`, `main()` kept; `/ENTRY:mainCRTStartup` for MSVC); start-up failures and crashes show a message box in a normal launch (never under `--auto`/`--perf`). (3) The default preset was High at 1920 x 1080: about 4.5 fps on the Intel UHD, which looks frozen. A normal launch on an Intel GPU now starts on Extra Low (the menu still offers all four). (4) A 1920 x 1080 window is taller than a 1080p laptop's usable screen, so the taskbar covered the viewfinder readouts; a normal launch opens maximized. (5) `findDataRoot` looks in the executable's own folder (and its parent) first, so an extracted package uses its own files from any working directory. Points 2–4 apply only to a normal launch (no `--auto`, `--perf`, `--res`); the behaviour, species, birds and safari state hashes equal those of the previous build. No missing DLL was involved: the exe imports only Windows system DLLs (static GCC runtime; OpenGL from the driver).

**Tests corrected (the game was right, the checks were not).** `focustest`: the "far terrain" check measured a fixed patch beside the stag in a 400 mm frame, which is grass at the stag's own 40 m; it now photographs the far surface F was pressed on (detail focused far 0.0300 vs focused on the stag 0.0024: PASS, 19/19). `audiotest`: the clip-count threshold still assumed the lion's five recordings (30 → 28), and the distance check compared whole-mix peaks, in which wind and footsteps outweighed a distant zebra bark; the mixer now meters the calls bus alone (`Audio::readCallPeak`) and the check uses it.

**Package.** `tools\package_release.ps1 -BuildDir <dir> [-OutDir D:\WILDLENS_release]` writes `D:\WILDLENS_release\WILDLENS\` (wildlens.exe, assets, shaders, cache\terrain.bin, photos, licenses with the library notices and the two asset credit files, README.txt from `tools\release_README.txt`, FILES_SHA256.txt) and `WILDLENS_2026-11-17.zip` (227,645,537 bytes, SHA-256 `A4E7D841…1031`; 219 files, 299 MiB extracted). It is outside the project and not part of the clean-up manifests. The release executables are also kept in `build_release_gcc\` (`SHA256.txt`).

**Verification of the ZIP.** Extracted with .NET into `D:\wl_ziptest\Run 4 independent\` (a path with spaces), every file hash-checked against FILES_SHA256.txt (218/218), then launched with no arguments from an unrelated working directory with PATH reduced to the Windows folders: log `Data root` = the extracted folder, Extra Low chosen, 0 not-responding samples during loading, then a sequence of real Windows input events (click "Enter the glen", W, Shift+W, mouse look, right button, F, E, left button, Tab, M, Esc, click "Quit to desktop"): responding at every step, photograph saved in the package's photos folder, clean exit, 0 ERROR lines. Then the full regression on the same exe: 41/41 PASS; unit tests 7,748 checks, 0 failures. Evidence: `evidence\release_check\` (focustest, regression).

**Why the earlier regression (`wildlife_focus\regression_final`) failed late.** From 19:40 its stages started and died within seconds with no error or crash line, and `navtest`'s state log kept being written after `wildlens.log` stopped, i.e. the log file was being replaced while the game ran. That coincides with clean-up 2 moving files; the rerun on the same source passes every stage. Its two `audiotest` failures and the `focustest` failure were the test defects above.

**Limits.** No person has played the release; synthesized input is not a human play-test. GCC build only (MSVC never run). One GPU (Intel UHD). The "data folders not found" message box was not exercised on this PC, because the exe still falls back to the compiled-in source path (`WL_ROOT`), which exists here. Paths with non-ASCII characters were not tested. The red deer models remain `demo-only`: the ZIP is for the college demonstration, not public redistribution (stated in its README).

## 11. Architecture reorganisation (2026-12-31, branch `architecture-reorganisation`)

Reorganised `src/` into self-explanatory top-level subsystems (`animals/`, `assets/`, `audio/`, `camera/`, `core/`, `game/`, `player/`, `rendering/`, `ui/`, `vegetation/`, `world/`, `main.cpp`) with zero gameplay, visual, asset, or third-party changes. Separated all data-driven species tuning profiles from `src/animals/shared/behaviour.cpp` into `src/animals/deer/red_deer.hpp`, `elephant/elephant.hpp`, `zebra/zebra.hpp`, `birds/birds.hpp`, and `other_species/fox_and_hare.hpp` without duplicating shared logic. Removed obsolete root cleanup CSVs (`cleanup_manifest.csv`, `cleanup2_manifest.csv`, `lion_removal_manifest.csv`, `project_size_before.csv`), `backup_pre_wildlife_focus/`, `build_wildlife_focus_gcc/`, `build_safari_gcc/`, and `evidence/cleanup2/`. Added consolidated documentation in `docs/` (`PROJECT_OVERVIEW.md`, `ARCHITECTURE.md`, `BUILD_AND_RUN.md`, `CONTROLS.md`) and updated `README.md`, `CMakeLists.txt`, and all `#include` paths across `src/`, `tests/`, and `tools/cook/`. Required baseline/runtime assets and regression inputs (`assets/`, `assets_src/`, `shaders/`, `third_party/`, `cache/`, `photos/`, `backup_pre_sprint2/`, `build_daylight_slim_gcc/`, `build_release_gcc/`, `build_zebra_work/`) remain intact.

---------------------------------------------------------------------------------------------------------------------------------------------

# PART II — THE EIGHT SPECIFICATION FILES (verbatim)


--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.1 verbatim: WILDLENS_CLAUDE_SPEC\CLAUDE.md -->

# WILDLENS — Agent Operating Contract

## 1. Mission

Build **WILDLENS**, a technically credible, visually distinctive wildlife-photography simulator. The central experience is not simply walking through a pretty landscape or looking at animated animals. The player must locate wildlife, observe its behaviour, make a responsible approach, operate a convincing interchangeable-lens camera, compose a photograph, capture it, and review the result.

The target is a polished, complete vertical slice with the quality discipline of a serious graphics project. Ambition is welcome; uncontrolled scope is not. Do not promise or attempt a giant open world, dozens of regions, hundreds of species, or a complete ecosystem simulation as an overnight deliverable. Make a small amount of content excellent before expanding it.

## 2. Non-negotiable constraints

- **Primary stack:** C++20, OpenGL 4.5 Core, GLSL 4.50, CMake, GLFW, GLAD, GLM, and Dear ImGui where useful.
- **Do not switch to Unity or Unreal.** A change of engine requires explicit user approval. Do not introduce a large framework merely to avoid implementing the graphics work.
- Target Windows first. Detect the actual compiler, GPU, driver, OpenGL version, display resolution, and available memory before making assumptions.
- Known reference hardware is an NVIDIA RTX 4050 Laptop GPU with 6 GB VRAM. Treat this as a budget to measure against, not permission to allocate all VRAM to one feature. The actual machine may differ; inspect it.
- Prefer a small, well-structured application over a generic engine framework. Build the product, not an architecture demonstration.
- Do not assume the user can continuously purchase cloud subscriptions, API credits, or paid assets. **Minimize cloud-token consumption and paid dependencies.** Research efficiently, batch related searches, use local tools, and do not delegate trivial work to expensive agents.
- No runtime dependency on cloud APIs. The finished application must run locally and offline unless a clearly optional feature is approved.
- Do not fabricate research, asset permissions, test results, screenshots, performance numbers, or implementation status.

## 3. Authority and working method

Read all existing project files and inspect the repository before changing anything. Preserve useful work. These eight specification files are the complete project instruction set; update them when necessary rather than creating a forest of additional Markdown files. Do not generate extra planning documents, daily logs, design documents, or duplicate specifications unless the user explicitly asks.

Use this authority order:
1. Explicit user instructions in the current conversation.
2. These project specifications.
3. Verified repository facts and reproducible experiments.
4. External research with recorded sources.
5. Your own assumptions, which must be labelled as assumptions.

If two instructions conflict, record the conflict in the relevant existing specification and follow the higher authority. Do not silently discard requirements.

## 4. Research before commitment

Before selecting regions, species, vehicles, or expensive graphics features:
- Inspect the local environment and repository.
- Research real candidate assets and their actual terms.
- Check whether each candidate has the required model, textures, rig, animation clips, compatible format, and redistribution rights.
- Compare the time and integration cost against visual benefit.
- Select a scope that can be completed and verified.

The initial idea list is a set of possibilities, not a promise to implement all of them. Do not build around an asset merely because its thumbnail looks good.

## 5. Asset and licensing discipline

Publicly viewable does not mean reusable. Verify rights for each asset and each relevant component (model, texture, animation, audio, reference image, dataset). Prefer CC0, public-domain material with verified status, or permissive licences whose conditions can be met. Record attribution and modifications where required. Treat non-commercial licences as unsuitable for a distributable project unless the user's intended use is confirmed and compatible. Do not assume that a website's general policy grants rights to individual uploads.

Do not bypass paywalls, authentication, rate limits, robots rules, or access controls. Do not scrape restricted libraries. If permission is unclear, do not package the asset; keep it out of the build and report the gap.

## 6. Engineering standards

- Keep simulation, rendering, camera/photography, asset management, input, UI, and audio responsibilities separated.
- Use RAII for GPU and system resources. Check shader compilation and program linking; report useful diagnostics.
- Handle missing assets and shader failures gracefully. Never silently substitute unrelated assets.
- Pin dependency versions and make the build reproducible. Avoid fragile runtime downloads.
- Use deterministic seeds for procedural placement and reproducible tests.
- Keep frame time, memory use, and VRAM visible during development.
- Avoid premature ECS, custom scripting languages, complex render graphs, editor frameworks, or networking. Introduce them only when a concrete requirement justifies the cost.
- Use meaningful names, small functions, clear ownership, and comments for non-obvious graphics or simulation logic.
- Do not leave placeholder systems presented as finished features.

## 7. Autonomous execution

You are expected to make sensible decisions without repeatedly asking the user to choose implementation details. Ask only when a decision is genuinely blocking, materially changes cost/licensing, or risks destroying existing work.

Work in gated stages:
1. Repository and machine inspection.
2. Targeted asset and feasibility research.
3. Scope selection and technical proof.
4. Complete playable vertical slice.
5. Visual, interaction, and performance polish.
6. Expansion only after the slice passes acceptance checks.
7. Packaging and final verification.

At each gate, state what is verified, what remains uncertain, and whether the next gate is justified. Do not spend tokens narrating routine actions. Prefer concise progress updates and concrete artifacts.

## 8. Definition of done

A feature is complete only when it builds, runs, is integrated into the actual application, has been exercised in the intended scenario, and has no known blocking defect. A visual feature also needs a screenshot or reproducible visual check. A performance claim needs a measured workload, resolution, settings, hardware, and method.

The final handoff must distinguish:
- Implemented and verified.
- Implemented but not fully verified.
- Prototype/approximation.
- Deferred.
- Blocked by asset rights, cost, or technical constraints.

Never describe a planned feature as implemented. Never claim the project exceeds another project merely by listing effects. Demonstrate quality through the running application and evidence.


--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.2 verbatim: WILDLENS_CLAUDE_SPEC\PROJECT_VISION.md -->

# WILDLENS — Product Vision and Scope

## 1. Product identity

**WILDLENS** is a wildlife-photography simulation in which the player behaves like a field photographer rather than a hunter or an unrestricted spectator. The core satisfaction comes from reading an animal's behaviour, choosing a position and lens, managing exposure and focus, and capturing a meaningful moment.

The project should feel like a coherent field experience. A beautiful landscape with static animals is not enough; a sophisticated camera UI attached to lifeless wildlife is not enough either. Environment, animal behaviour, camera operation, and photographic review must work together.

## 2. Core player loop

1. Choose an expedition, location, time, and available equipment.
2. Enter the environment and learn its terrain, light, weather, and wildlife activity.
3. Travel on foot or in a suitable vehicle if one is justified by available assets and implementation time.
4. Detect wildlife through observation, sound, tracks, binoculars, or visible movement.
5. Read behaviour and approach without causing unreasonable disturbance.
6. Select a lens and camera settings.
7. Compose, focus, expose, and capture the moment.
8. Review the image with the settings used and receive useful photographic feedback.
9. Add the photograph and species observation to a journal or portfolio.

The loop must be playable from beginning to end. A collection of disconnected demos does not count as a vertical slice.

## 3. Scope: decide from evidence

The concept has potential environments including savanna, tropical rainforest, arctic tundra, desert, temperate forest, wetlands, alpine/mountain, tropical coast/islands, boreal forest, and woodland. These are candidate biomes, not a first-release checklist.

After research, choose the smallest scope that can demonstrate the full loop at high quality. A strong first slice may contain:
- One carefully selected environment with a distinct visual identity.
- A small number of high-quality, correctly licensed animal assets.
- At least one convincing animal behaviour sequence, not just idle animation.
- A functional camera with multiple focal lengths and meaningful exposure/focus controls.
- A complete photo capture and review loop.
- A time-of-day and/or weather variation if it can be completed without undermining the core.
- One traversal method. Add a vehicle only if a suitable asset and believable interaction can be delivered.

Do not force a fixed number of species, biomes, missions, or vehicles. The agent must justify its selection based on asset availability, animation quality, implementation cost, visual variety, and performance.

## 4. Experience priorities

Prioritize in this order:
1. The camera feels understandable and rewarding to operate.
2. Animals move and behave believably at normal viewing distances.
3. The chosen environment has convincing scale, lighting, terrain, and vegetation.
4. The player can complete a satisfying expedition and review photographs.
5. Performance and interaction are stable.
6. Additional content expands variety without degrading quality.

A small number of excellent, integrated systems is better than a large menu of shallow features.

## 5. Photography quality

A good photograph should not simply mean “the animal is close and centred.” Assessment may consider:
- Focus accuracy and subject sharpness.
- Exposure and highlight/shadow detail.
- Composition, framing, visual balance, and background separation.
- Behavioural timing and whether the image captures a meaningful action.
- Visibility, obstruction, and species identification.
- Motion handling: frozen action or intentional motion blur.
- Context: habitat and environmental storytelling.
- Ethical distance and whether the photographer caused disturbance.

The scoring system should explain feedback and reward learning. Avoid arbitrary score multipliers that contradict photographic practice.

## 6. Modes and progression

Possible modes:
- **Photography Expedition:** curated objectives, limited equipment, and a clear session goal.
- **Free Exploration:** low-pressure discovery and photography.
- **Wildlife Observation:** emphasis on observing, identifying, and learning animal behaviour.

Implement only the modes that naturally emerge from the vertical slice. A single polished expedition mode is preferable to three incomplete modes.

Progression can unlock equipment, field notes, locations, or photographic challenges. Do not add grind, currencies, or complex progression merely to imitate commercial games.

## 7. Wildlife ethics and educational integrity

The player should be encouraged to maintain respectful distances and avoid disturbing animals. Do not reward harassment, baiting, chasing, or manipulating wildlife into dangerous situations. If disturbance is simulated, communicate it clearly and keep the model simple and defensible.

Species descriptions, habitat labels, and behaviour notes must be sourced. Clearly distinguish known facts from simplified gameplay behaviour. Do not imply that the simulation reproduces an entire ecosystem or scientifically validated animal cognition.

## 8. Visual and interaction identity

Aim for cinematic but credible field photography. Avoid excessive bloom, oversaturated grading, implausible animal proportions, repetitive vegetation, obvious animation loops, and a generic game HUD. Interface elements should support fieldwork: camera settings, focus state, exposure meter, lens, map/compass, journal, and photo review.

Do not reproduce protected camera branding, logos, or exact industrial designs. Create an original camera body inspired by common photographic ergonomics.

## 9. Explicit non-goals for the first slice

Unless research demonstrates an unusually low-cost path, defer:
- Ten complete biomes.
- Dozens or hundreds of species.
- Full migration and population ecology.
- Fully simulated predator-prey ecosystems.
- Multiplayer, online accounts, cloud saves, or live services.
- A huge seamless open world.
- Deep vehicle simulation across multiple vehicle types.
- Photorealistic simulation of every optical imperfection.
- A custom game editor or general-purpose engine.

These may be future directions. They are not prerequisites for a credible first release.


--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.3 verbatim: WILDLENS_CLAUDE_SPEC\ENGINE_ARCHITECTURE.md -->

# WILDLENS — Engine and Software Architecture

## 1. Technical baseline

Use a native application built with:
- C++20.
- OpenGL 4.5 Core and GLSL 4.50.
- CMake.
- GLFW for windowing and input.
- GLAD for OpenGL function loading.
- GLM for mathematics.
- Dear ImGui for development tools and suitable in-game panels.

Verify installed compiler, SDK, GPU driver, and OpenGL capability before pinning versions. Pin dependency versions and make setup reproducible. Do not fetch arbitrary latest dependencies at every build. Avoid cloud services and runtime network requirements.

## 2. Architecture principle

Build the smallest modular architecture that supports the actual game. Do not build a general-purpose engine. Separate responsibilities enough to make systems testable, but do not create dozens of tiny modules or introduce an ECS/render graph/editor because they are fashionable.

Suggested logical boundaries:
- **Application/platform:** startup, window, input, timing, lifecycle.
- **Renderer:** GPU resources, shaders, materials, render passes, lighting, post-processing.
- **World:** scene data, terrain, environment objects, streaming and visibility.
- **Simulation:** weather state, deterministic random sources (the lighting is one fixed daylight; there is no game clock, see section 14).
- **Wildlife:** animal instances, animation, behaviour, navigation.
- **Photography:** camera body, lens, exposure, autofocus, image capture and review data.
- **Assets:** loading, caching, validation, provenance manifest.
- **UI/audio:** user interface, field guide, sound and ambience.
- **Tests/tools:** unit tests, diagnostics, asset validation and profiling.

These are logical boundaries; they do not require one directory or library per bullet.

## 3. Scene representation

Choose either a lightweight component model or a small ECS only after examining the number and kinds of entities expected in the vertical slice. Explain the choice briefly in code or this file. Avoid implementing two competing scene systems.

Use consistent world units and coordinate conventions. Define forward/up axes, handedness, asset scale, and camera conventions. Imported assets must be normalized through a documented conversion path rather than patched individually throughout gameplay code.

## 4. Rendering structure

Use a clear frame sequence, for example:
1. Update simulation and camera.
2. Determine visible terrain, wildlife, and environment objects.
3. Render shadow maps.
4. Render opaque geometry and sky/atmosphere.
5. Render vegetation/transparency with deliberate ordering.
6. Render water and other special materials as required.
7. Apply HDR post-processing and tone mapping.
8. Render UI and debug overlays.

Only add passes that the scene needs. Define framebuffer formats and resize handling. Use sRGB correctly and keep lighting, exposure, and tone mapping consistent. Avoid hidden state leakage between passes.

## 5. Resource management and diagnostics

- Wrap OpenGL objects in RAII types with explicit ownership and safe destruction.
- Check shader compile and link status and include complete diagnostic logs.
- Enable OpenGL debug output in development builds where supported.
- Avoid unnecessary GPU stalls and synchronous readbacks.
- Use asynchronous loading only where it improves observed loading behaviour; complexity must be justified.
- Cache shared meshes, textures, and materials. Prevent duplicate uploads.
- Handle missing or corrupt assets with actionable errors and safe fallbacks.
- Make resource lifetime and thread ownership explicit. OpenGL context access must remain controlled.

## 6. Asset pipeline

Prefer glTF 2.0 for model, material, skeleton, and animation interchange when the selected assets support it. Use an importer such as Assimp only if needed and pin/test its version. Validate transforms, normals, tangents, UVs, skin weights, skeleton hierarchy, and animation channels at import time.

Create a small repeatable asset conversion path for texture compression, mipmaps, mesh optimization, and LOD generation if needed. Do not make the build depend on a paid DCC application. Record source and licence metadata in the asset manifest.

## 7. Simulation and time

Keep simulation state independent of rendering frame rate. Use a fixed or controlled simulation timestep where appropriate, with interpolation for rendering. Use deterministic seeds for procedural placement and reproducible tests. Weather should be explicit state, not arbitrary shader-only effects disconnected from the world; the sun is explicit, constant state too (`Environment`, section 14). (The original text also asked for time-of-day state; the time of day was removed on 2026-11-15.)

## 8. Input, camera, and UI

Centralize input mapping and allow camera/gameplay contexts to consume actions without hard-coded key checks scattered across the codebase. Support mouse sensitivity and basic remapping if practical. Keep camera operation usable while the UI is visible. Development overlays should expose FPS/frame time, GPU timings where available, visible entity counts, draw calls, texture memory estimates, and asset-loading status.

## 9. Performance architecture

Design for culling, LOD, instancing, batching, mipmaps, and selective streaming. Avoid rendering off-screen wildlife and vegetation at full detail. Avoid per-object draw calls for large repeated populations. Measure CPU and GPU costs separately where possible. Track VRAM and texture allocations; never assume the 6 GB reference GPU can hold every high-resolution asset simultaneously.

## 10. Build and delivery

Provide a clear CMake configure/build/run path, preferably presets or concise commands. The application should build without requiring cloud credentials. Keep dependencies pinned and document any manual setup in this file. Add automated tests for pure simulation and photography mathematics. A clean checkout should be buildable with the documented process.

## 11. Architecture decision discipline

For any major choice (ECS vs lightweight scene, importer, audio library, terrain strategy, animation approach), compare no more than a few credible options and choose one. Record the reason and trade-off here. Avoid long architecture essays and speculative abstractions. The architecture is successful when it makes the vertical slice easier to implement, debug, and extend—not when it looks elaborate on paper.


## 12. Build, run, and decisions (recorded 2026-11-08)

Build (Windows, Visual Studio 2022 Build Tools, CMake 3.24+). All libraries are vendored and pinned in `third_party/`:
```
cmake --preset vs2022
cmake --build build --config Release
build\Release\wl_tests.exe
build\Release\wildlens.exe
```
Options: `--res W H`, `--fullscreen`, `--seed N`, `--auto evidence|flow|behaviour|determinism|animqa --out DIR`, `--perf SECONDS`. F3 shows live timings.

Rebuilding data (only if changing source assets): `tools/fetch_assets.ps1`, `wl_cook assets_src assets`, then `tools/realworld/build_realworld.py assets_src/realworld assets/realworld` (Python with numpy, scipy, tifffile, imagecodecs, pyproj, pillow). `assets/` holds everything the game needs at runtime; `assets_src/` (1.3 GB) can be removed for a demo. `cache/terrain.bin` rebuilds automatically.

Decisions:
- **Scene:** plain arrays per kind. Counts are small and homogeneous, so an ECS adds nothing.
- **Forward with a full depth prepass, not deferred:** one sun plus IBL; the prepass makes foliage cheap and supplies SSAO before shading.
- **Reversed-Z, infinite far plane:** needed for 10 cm to 24 km.
- **Terrain:** CDLOD over a 1.5 m, 6.1 km DEM-derived grid, plus a far ring from the same DEM.
- **Importer:** cgltf and a cooker to `.wlm`/`.wlt` (BC1/BC3/BC5), avoiding runtime parsing. No Assimp.
- **Trees:** every needle in the Poly Haven scans (17 M triangles) is replaced by cards whose atlas is rasterised from those needles, plus baked impostors.
- **Photographs:** averaged lens and time samples, not post-effect blur, so aperture and shutter produce real results. The viewfinder uses a fast gather approximation using the same thin-lens formula.
- **Streaming data:** three-region persistently mapped ring buffers, so uploads do not stall on the GPU.
- **Animation:** in-place clips, playback rate matched to measured foot speed. No root motion, no foot IK yet.


## 13. Sprint 2 and Sprint 3 changes (recorded 2026-11-15)

Each item says what the original text above required, what is now implemented, what is deferred, and any new decision. Nothing here describes a proposal as done.

**Playable area (original: the Glen Affric map was 6.1 km across; Sprint 2 decision: a controlled 2 km × 2 km demo reserve).** Implemented in `src/world/reserve.{hpp,cpp}` (pure, unit-tested): the reserve is **x −1900…+100 m, z −900…+1100 m** (x east, −z north; 4.0 km², about 10 % water, 38 % pine wood, 31 % heather, 8 % ground above 200 m). The player is clamped exactly to the reserve; animals spawn at least 30 m inside it and are clamped 4 m inside; flight and flee goals are clamped; vegetation is scattered only inside it. The 6.1 km terrain, `cache/terrain.bin` and the cooked assets are unchanged and remain as backdrop beyond the line (bare hillside). Spawn areas (centres, radii) are in `reserve.cpp`.

**Navigation (new in Sprint 2; the original text only asked for "a map/compass if it contributes").** `src/world/mapview.{hpp,cpp}` (map projection, bearings, compass labels, distance text), `src/world/pathfind.{hpp,cpp}` (grid A* used by the route tests) and `src/game/nav_ui.cpp` (minimap, full map, compass marker, tracker line). Keys: **`M` full map** (Esc closes), **`T` cycle the tracked objective/animal**, **`N` minimap heading-up / north-up**, **`X` exposure mode** (moved from `M`, which the map now owns), **`R` cycle the photograph size** (Sprint 3). Clicking an animal or an objective on the map tracks it; map clicks never take a photograph. If the tracked animal becomes unavailable the game falls back to the nearest of its species, or stops with a message. Positions are exact and live ("easy" mode); a harder "last seen" mode is deferred.

**Capture pipeline (original section 4 and the photography spec: averaged lens and time samples).** Sprint 3 keeps the averaging (24 sub-frames of thin-lens, shutter-time and sub-pixel samples) and moves it into a job that can be tiled and spread over many frames (`PhotoCapture::begin/step/cancel`, see `PHOTOGRAPHY_AND_GAMEPLAY.md` sections 11–12). Architecture decisions: (1) tiles use sub-rectangles of one off-axis projection so every tile agrees on geometry; (2) the cascades are fitted to the whole frame, not the tile (`RenderOptions::cascadeAspect`); (3) the HDR image is assembled in one lean `RGBA16F` target (`Targets::createLean`) and developed once; (4) work is sliced by measured GPU time; (5) PNG encoding runs on a worker thread; (6) the job allocates its own targets, so the live renderer is never reconfigured for a photograph. New pure module `src/photo/png_meta.{hpp,cpp}` (CRC-32, `tEXt` insertion and inspection).

**Wildlife behaviour (original: finite-state machine per species family).** `src/wildlife/behaviour.{hpp,cpp}` holds the species `BehaviourProfile`s and the pure `brainStep`; `wildlife.cpp` maps the Brain's mode to the existing behaviour states. See `WILDLIFE_AND_ANIMATION.md` section 11.

**Quality presets (new; original: "provide scalable quality settings if performance varies").** Four presets: Extra Low (`--extra-low`, Sprint 3), Low, Medium, High (`--quality 0|1|2`; menu and pause "Quality"); `--render-scale S` overrides the internal resolution. Low renders at 2/3 resolution with 2 shadow cascades, billboard tree shadows beyond about 13 m, thin and short grass, shorter LODs, no planar reflection, no SSAO and no fur shells; Extra Low halves the internal resolution and shortens LODs and grass further. Table in `GRAPHICS_AND_ENVIRONMENTS.md` section 12; measured results in `IMPLEMENTATION_AND_VERIFICATION.md` section 10.

**Frame loop (Sprint 3 change to the Sprint 1 design).** `Game::frame` used to wait for the GPU to finish the previous frame (a fence) before doing any CPU work, so CPU and GPU time added up. It now waits for the frame before that (two fences, `frameFence_[2]`): the CPU may be one frame ahead, the persistently mapped three-region streaming buffers already allow it, and the GPU timers never stall. Measured −27 % frame time at Low with an identical picture; the cost is one extra frame of input latency. `WL_OPT_OFF=overlap` restores the old wait; `WL_OPT_OFF=lite` and `tshadow` switch off the Low-preset shading shortcuts, so one build can be compared with and without each change.

**Build (original: CMake, a clean checkout must build).** The documented MSVC path (`cmake --preset vs2022`) has **not been run** in Sprint 2 or 3. The verified build is a portable GCC 16.2 / CMake / Ninja toolchain outside the project (`tools/build_mingw.ps1`, default output `D:\wl_build\sprint2`; Sprint 3 builds went to `D:\wl_build\sprint3`). A GCC build is not evidence that MSVC builds. The Sprint 2 GCC executables are kept in `build_sprint2_gcc/`; the original MSVC build in `build/` is untouched.

**Scripted verification (new).** `--auto <scenario>` runs a deterministic fixed-step (1/30 s) script that ignores physical keyboard and mouse input, so a run cannot be disturbed by the person at the machine and cannot send input to other applications. Scenarios: `evidence`, `flow`, `behaviour`, `species`, `birds`, `mammals`, `navverify`, `route`, `reservetour`, `tracking`, `navshots`, `qualitycompare`, `phototest`, `determinism`, `animqa`. `tools/run_sprint2_regression.ps1` runs the battery and prints PASS/FAIL; `tools/run_overnight_scenario.ps1` runs one scenario and keeps the owner's `wildlens.log`. The diagnostic environment variables `WL_GL_DEBUG`, `WL_SHADOW_SKIP`, `WL_DIAG_SKIP` and `WL_DEBUG_RAFT` do nothing unless set.

**Driver defect (Sprint 2).** On the Intel UHD driver an integer joint-index vertex attribute read as zero, which collapsed every skinned animal to a point at close range. The joint indices are now a float attribute, rounded in `mesh.vert` (`assets.cpp`); the cause is inferred from the fix, not confirmed on a second GPU.

## 14. Fixed daylight, slimmed project, relocated source scan (recorded 2026-11-15)

**Environment.** `struct Environment` (`src/world/world.hpp`) holds weather and one constant sun; it has no hour, no clock speed and no "sun up" flag. `src/world/environment.cpp` (new, part of the unit-tested `wl_logic` library) computes the sun once in the constructor from the constants `kSolarHour = 12.0`, `kDayOfYear = 270`, `kLatitude = 57.27`. `update(dt)` only advances the sim time (wind, water and cloud motion) and the ground wetness. `setWeatherPreset(0..2)` sets cloud, fog, wind, rain and wetness only; `weatherName` and `weatherNote` give the menu, metadata and tests one source of text. The renderer's per-frame uniform block receives the same sun every frame; the hill-shadow map is therefore marched once (it re-marches only when the sun moves). The sky-view table and the environment cube still run on their existing schedule (every frame and every 45 frames); with a constant sun they could be cached, which was not done because the cost is small and the look must not change.

**Build.** `CMakeLists.txt` adds `src/world/environment.cpp` to `wl_logic`. Verified with the portable GCC toolchain (`tools/build_mingw.ps1`); the MSVC path is still not verified.

**Asset source archive.** The 905 MB scan `assets_src/trees/pine_tree_01/pine_tree_01.bin` now lives outside the project (`D:\wl_archive\WILDLENS_assets_src\...`). `wl_cook` reads a glTF buffer that is missing next to its `.gltf` from an archive folder named by `WL_ASSET_ARCHIVE` or by `assets_src/EXTERNAL_SOURCES.txt` (`externalSourceRoot()` in `tools/cook/cook_main.cpp`); with neither it stops with a message. `assets_src/ARCHIVE_MANIFEST.csv` records size and SHA-256; `tools/archive_source.ps1 -Verify` checks the archive and `-Restore` copies the file back. The cooker is deterministic (two runs, 36 files, identical), and a recook through the archive is byte-identical to a recook from the original location. It is not byte-identical to the shipped `assets/` (meshes and needle atlases differ, bark textures match): the shipped files came from another cooker build, so **do not recook into `assets/` without a visual comparison**.

**Tools added.** `tools/size_audit.ps1` (hashes and sizes of every file), `tools/slim_project.ps1` (staged, hash-verified clean-up with a log and a manifest), `tools/archive_source.ps1`, `tools/run_daylight_regression.ps1`.


--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.4 verbatim: WILDLENS_CLAUDE_SPEC\GRAPHICS_AND_ENVIRONMENTS.md -->

# WILDLENS — Rendering, Biomes, and Environmental Systems

## 1. Visual target

Aim for a convincing photographic environment, not a pile of expensive effects. The viewer should believe in the scale, lighting, materials, weather, and relationship between wildlife and habitat. Prioritize silhouette, composition, lighting, ground contact, vegetation density, and atmospheric depth before adding advanced post-processing.

## 2. Core rendering

Implement a stable PBR workflow with physically sensible material parameters, consistent units, image-based lighting where practical, HDR rendering, correct sRGB handling, and a controlled tone mapper (ACES or another justified filmic curve). Avoid arbitrary per-material brightness hacks.

Use a sky and sun model appropriate to the selected environment. The game has one fixed daylight (section 13, 2026-11-15): sun direction, colour, intensity, sky, shadows, and exposure stay coherent with each other and do not change during an expedition. There is no day cycle, no afternoon, dusk or night; weather is a separate state that never moves the sun. (The earlier wording asked for a coherent time-of-day cycle; that requirement was withdrawn.)

## 3. Terrain and environment

Select the terrain method based on the chosen biome and available assets:
- Heightmap terrain with chunking and distance-based LOD for broad natural landscapes.
- Mesh-based terrain for compact authored areas or distinctive rock formations.
- Procedural terrain only where it produces controlled, repeatable results.

Vegetation should be distributed using biome-aware rules, slope/height masks, clustering, and deterministic seeds. Avoid uniform random scatter. Use GPU instancing for repeated plants, grass, rocks, and distant trees. Use multiple meshes/material variations and scale/rotation ranges to reduce visible repetition.

Use LODs and culling for trees, shrubs, rocks, and grass. Alpha-tested foliage needs careful sorting/shadow treatment. Wind animation should be subtle and coherent, not a uniform sine-wave wobble across every plant.

## 4. Lighting and shadows

Use shadow mapping with cascaded shadow maps for a large outdoor scene if needed. Tune cascade splits, bias, resolution, and filtering to avoid acne, peter-panning, and unstable edges. Add contact cues through geometry, ambient occlusion, or a restrained contact-shadow method. Do not stack expensive shadow techniques without measuring their benefit.

## 5. Atmosphere and weather

Potential systems include:
- Height/distance fog and atmospheric perspective.
- Volumetric fog or light shafts only if performance and visual testing justify them.
- Dust, rain, snow, insects, pollen, and wind-driven particles.
- Cloud layers or a procedural sky.
- Wet surfaces and puddles.
- Water with reflection/refraction approximations suited to the camera distance.

Weather must affect the scene consistently: visibility, lighting, ground appearance, vegetation response, and optionally animal activity. Avoid adding a weather menu whose settings change only particle colour.

## 6. Water

If the selected biome needs water, implement a credible water surface with Fresnel response, roughness variation, depth colour, and appropriate reflection/refraction approximations. Use planar reflections or screen-space methods only when their cost and artefacts are acceptable. A simple well-lit water surface is preferable to a broken, expensive reflection system.

## 7. Animal materials

Animal materials are species-specific. Fur, feathers, scales, skin, beaks, eyes, and wet surfaces require different treatment. Use the asset's available maps and topology as the baseline. Consider subsurface approximation for skin, layered feather shading, or shell/strand fur only where the mesh and performance budget support it.

Eyes deserve special attention: correct placement, scale, corneal highlight, iris/pupil contrast, and gaze direction contribute disproportionately to perceived life. Do not add a costly universal fur shader if the chosen models are not designed for it.

## 8. Post-processing

Use a restrained pipeline: exposure/tone mapping, optional bloom, anti-aliasing, and subtle colour grading. Vignette, chromatic aberration, lens dirt, film grain, and depth of field should be optional and understated. Do not make every frame look like a heavily processed trailer. In the photography view, separate the simulated camera image from the game's presentation where practical.

## 9. Resolution and VRAM policy

Do not use 4K textures as a blanket requirement. Choose resolution based on projected pixel coverage and viewing distance. Use mipmaps and GPU compression (BC formats where supported), texture atlases or arrays where sensible, and streaming/unloading for assets outside the active area. Track memory. Keep hero close-up assets detailed while background assets remain economical.

The known reference GPU has 6 GB VRAM. Establish practical quality presets and measure them. Use LOD, frustum/occlusion culling, instancing, and reduced shadow/foliage distance before sacrificing the visual identity of the main subject.

## 10. Biome selection

Do not implement every candidate biome. Select the environment that offers the strongest combination of:
- Available licensed environment assets.
- High-quality animal models and animation.
- A distinctive photographic experience.
- Feasible terrain and vegetation complexity.
- Manageable performance and integration effort.

The selected environment should feel authored and coherent. A small, carefully composed reserve is acceptable; an enormous empty landscape is not.

## 11. Visual verification

Capture repeatable screenshots of:
- Wide establishing view.
- Mid-distance animal in habitat.
- Close-up animal material and eyes.
- Camera/viewfinder view.
- The fixed daylight (formerly "dawn or dusk lighting").
- Any implemented weather state.
- Water/vegetation/vehicle only if included.

Inspect for texture repetition, floating objects, clipping, shadow artefacts, unrealistic scale, excessive fog, harsh tone mapping, and obvious LOD popping. Fix the most visible defects before adding new effects.


## 12. Quality presets as implemented (Sprint 2 and Sprint 3, recorded 2026-11-15)

**Original requirement (sections 2 and 9, and `IMPLEMENTATION_AND_VERIFICATION.md` section 3):** scalable quality settings if performance varies; a 60 FPS target as a goal, not a reason to cripple quality. **What exists:** four presets, chosen in the main menu, the pause menu, or with `--quality 0|1|2` and `--extra-low`; `--render-scale S` overrides the internal resolution for measurement. Internal resolution is a fraction of the window and is upsampled; the photograph job ignores the live preset (`PHOTOGRAPHY_AND_GAMEPLAY.md` section 11).

| | Extra Low | Low | Medium | High |
|---|---|---|---|---|
| Internal resolution | 0.5 | 0.667 | 0.85 | 1.0 |
| Shadow cascades | 2 | 2 | 3 | 4 |
| Tree shadows | billboards beyond ~13 m | same | mid-detail | full |
| Grass density / range | 0.12 / 0.45× | 0.22 / 0.6× | 0.7 / 0.85× | 1 / 1× |
| Terrain and tree LOD distances | 0.45× | 0.6× | 0.85× | 1× |
| Planar water reflection, SSAO | off | off | on | on |
| Animal fur shells | off | off | on | on |
| Lighting shortcuts (6 shadow taps, one cloud-shadow octave, cheaper terrain material, terrain shadow in cascade 0 only) | on | on | off | off |

Extra Low and Low are the integrated-GPU presets. The measured frame rates on an Intel UHD, the honest limits of the 30 fps claim and what would have to change to reach it at a higher resolution are in `IMPLEMENTATION_AND_VERIFICATION.md` section 10. Visual comparison frames of all four presets at the same views: `evidence/overnight/performance/quality_compare/`. Extra Low is visibly softer, with sparse grass tufts and simpler distant trees, but still reads as moorland; Low keeps a denser sward. A change that was not worth keeping on its own: the shading shortcuts save only about 5 % GPU time; the large wins were resolution, grass and LOD, and letting the CPU run a frame ahead of the GPU (`ENGINE_ARCHITECTURE.md` section 13).

## 13. One fixed daylight (recorded 2026-11-15)

**Decision (owner):** the game has no time of day. The environment is a single daytime state; the earlier "golden evening", "misty dawn" and the running in-game clock are gone.

- **Lighting.** The sun is fixed for the whole expedition: solar time 12:00, 27 September, latitude 57.27 N, which puts it 30.2 degrees above the horizon, almost due south (azimuth 179.9). The solar-position and atmospheric-transmittance code is unchanged; it is evaluated once (`Environment` constructor, `src/world/environment.cpp`). Sky, sun, shadows (cascades, hill shadow, cloud shadow), ambient light, fog colour and exposure all derive from that one sun, so they stay coherent. There is no afternoon, dusk or night, and nothing in the game can move the sun.
- **Weather is separate.** Three weather states remain, with their former cloud, fog, rain, wind and wetness values unchanged: **Clear**, **Misty** and **Overcast showers** (`Environment::setWeatherPreset`). Choosing weather never changes the lighting.
- **Photographs** use the same light: PNG metadata has `Wildlens:Lighting` ("Fixed daylight, sun 30 deg above the horizon, azimuth 180 deg") and `Wildlens:Weather`; the game-clock field was removed. Auto exposure meters the brighter light normally (1/800 s at f/5.6, ISO 400 in the evidence viewfinder frame, where the old evening light needed 1/160 s).
- **Removed:** the in-game clock and its HUD label, the "Taken at" line in the photograph review, the time-of-day wording in the menu, the 21:00 clamp, the twilight sun-colour path. No texture, shader, model or sound was exclusive to a time of day, so no asset was deleted.
- **Verification:** unit tests (`testEnvironment`), the scripted scenario `--auto daylight` (sun identical in every weather and after 3 simulated hours, weather still differs) and the regression battery; see `daylight_only_report.md` and `final_regression_report.md`.
- **Performance note.** The measurements in section 12 and `IMPLEMENTATION_AND_VERIFICATION.md` section 10 were taken in the golden-evening light; the higher sun shortens the shadow-caster tube (about 190 m to 80 m). New frame rates in the same scripted walk are recorded in `IMPLEMENTATION_AND_VERIFICATION.md` section 11.


--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.5 verbatim: WILDLENS_CLAUDE_SPEC\PHOTOGRAPHY_AND_GAMEPLAY.md -->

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


## 11. Capture resolution and pipeline (Sprint 3, implemented 2026-11-15)

**Original requirement (sections 4–5 above):** a capture stores the image with its settings and metadata, and review shows the actual captured result. Sprint 1 fixed the size at 1800 × 1200 and froze the game for 15–35 s per shot.

**Updated implementation** (`src/photo/capture.{hpp,cpp}`, `src/photo/png_meta.{hpp,cpp}`; verified with the `phototest` scenario, figures in section 12):

| Setting | Pixels | Megapixels | Notes |
|---|---|---|---|
| Standard (default) | 1800 × 1200 | 2.2 | one render, identical to the Sprint 1/2 size |
| High | 3000 × 2000 | 6.0 | rendered in 16 tiles |
| 4K long edge | 3840 × 2560 | 9.8 | rendered in 25 tiles |

- All sizes are **native 3:2** (the sensor's aspect). The largest is called "4K long edge" because its long side is 3840 px; it is **not** 3840 × 2160 (16:9), and nothing is upscaled: every pixel is rendered at the saved resolution.
- **Selection:** "Photograph size" in the main menu and the pause menu, key `R` in the field (cycles; shown in the viewfinder help line), command line `--photo-res N` (0, 1, 2). An invalid index (negative or too large) falls back to Standard and is logged.
- **Tiled rendering.** Frames over 2.2 MP are split into tiles (core 768 × 512 plus a 64 px margin for the screen-space effects). Each tile uses the exact sub-rectangle of the whole frame's off-axis projection, so field of view, perspective, lens and sub-pixel jitter are identical in every tile; thin-lens depth of field, shutter-time motion blur and sub-pixel anti-aliasing come from the same 24 sub-frame samples for every tile (the sample pattern depends only on the sub-frame index). Shadow cascades are fitted to the whole frame once, and animal head-look state is saved and restored per sub-frame, so tiles agree on shadows and poses. Tile cores are copied into one lean RGBA16F image (about 9 bytes per pixel); bloom, white balance, noise and tone mapping then run **once over the whole frame**, so they cannot leave seams. Frames of 2.2 MP or less (Standard) are one tile with no margin, exactly the previous pipeline.
- **Responsive capture.** Pressing the shutter takes a snapshot of the world (the simulation is frozen for the duration of the exposure job), shows the frozen frame with a progress panel (tile and sample counts, percentage, estimated time) and keeps drawing and handling the window; the work is done in GPU-timed slices (a few hundred ms per frame, `glFinish` per unit) so the window never stops responding. `Esc` cancels: nothing is saved, the live view returns. A second capture cannot start while one is running. PNG encoding and writing happen on a worker thread. File names are unique (`WILDLENS_NNNN_Subject.png`); an existing photograph is never overwritten. Photograph textures kept in memory for review are limited to a 400 MB budget.
- **Subject analysis** (visibility, framing, focus) runs on a fixed 960 × 640 frame, so scores do not depend on the saved size.
- **PNG metadata** (`tEXt` chunks, written by our own code, validated by `inspectPng` in the tests): `Software`, `Title`, `Description`, `Creation Time`, `Wildlens:Subject`, `SubjectDistanceM`, `Lens`, `FocalLengthMm`, `Aperture`, `ShutterSpeed`, `ISO`, `ExposureCompensationEV`, `ExposureMode`, `WhiteBalanceK`, `FocusMode`, `FocusDistanceM`, `FocusLocked`, `Weather`, `GameTime`, `WorldPosition`, `HeadingDeg`, `Resolution`, `Samples`, `Score` (24 chunks). Every value comes from the camera and game state at the moment of exposure; there is no invented EXIF-style data.
- **Photo-mode quality:** the exposure job always renders with the High settings (full-detail animals and fur shells, four shadow cascades fitted around the focus distance, SSAO, planar reflection, particles) whatever the live preset is; animal LOD is chosen from the lens (50° / field of view), and texture filtering is the same 8× anisotropic filtering as in play, supersampled by the 24 sub-frames. The live preset and render scale are untouched, so there is nothing to restore after success, failure, cancel, an invalid size or a window resize (checked in `phototest`).

**Deferred / not claimed:** the capture is long on integrated graphics (section 12); it is not interruptible mid-tile other than by cancelling the whole job; no RAW or EXIF container (PNG text chunks only); no bracketing; the Intel UHD frame budget was set with `glFinish` per unit, not a profiler-driven scheduler; JPEG export is not implemented.

## 12. Capture acceptance results (Sprint 3, Intel UHD Graphics, GCC build)

`wildlens.exe --auto phototest` (1280 × 720 window, live preset Low), run `evidence/overnight/photo_capture/run1`:

| Size | Tiles | Capture time | PNG | Peak GPU memory (estimate) | Result |
|---|---|---|---|---|---|
| 1800 × 1200 | 1 | 9.0 s | 5.2 MB | ~190 MB | decoded 1800 × 1200, 24 text chunks, content OK |
| 3000 × 2000 | 16 | 95.6 s | 13.7 MB | ~160 MB | decoded 3000 × 2000, metadata OK |
| 3840 × 2560 | 25 | 144.6 s | 22.0 MB | ~240 MB | decoded 3840 × 2560, metadata OK |

Also checked: invalid size indices (99, −5) produce a Standard photograph; cancelling a running 4K job leaves no file and a working live view; a second job is refused while one runs; the review screen shows the final image and scores it; a tiled render (3 × 3 tiles of 600 × 400) differs from a single render of the same instant by a mean of 2.10/255 over the frame and 2.10/255 inside the ±3 px seam zone, i.e. no seam signature. The in-game evaluator (focus, exposure, composition, visibility, motion, moment) works on the 4K image and correctly reported a missed focus on a deliberately mistimed shot. Durations are from one GPU session and will vary by about ±30 % with this machine's timing noise. They were measured with the live preset on Low, where an exposure uses **24 sub-frame samples**; at the High preset it uses 40–64 (more for wide apertures and slow shutters), so the same sizes take roughly 1.7–2.7× longer there. Capture time is proportional to pixels × samples; on this 24-EU integrated GPU a 4K-long-edge photograph is a two-and-a-half-minute job, which is why the responsive, cancellable pipeline matters more than the speed.


## 13. Focus is manual and one-shot (changed 2026-11-17)

This section replaces the autofocus clauses of section 4 (focus point selection, half-press, single or continuous autofocus, tracking).

* **Removed.** Both autofocus modes, the nine autofocus points and their keys (V, B), the half-press, the subject lock and the tracking of an acquired animal, and the "snap" that pulled focus onto an animal's head. Nothing in the camera focuses by itself, and the shutter button does not focus.
* **What F does.** With the camera raised, F reads the scene depth under the centre of the frame once (the median of a 5 x 5 pixel window of the depth buffer, so a blade of grass or an antler edge does not decide it) and the lens drives there in an eased pull (0.15 to 1.2 s, scaled by the lens's focus speed in dioptres). The reticle is amber while the lens moves and green on arrival, with the confirm beep and the readout "MF set". If the point is sky, or nearer than the lens can focus, the reticle flashes red, a hint says why, and the focus does not change. Nothing re-measures afterwards: a subject that moves, a camera that swings away, or a zoom leaves the focus where it was until F is pressed again. The focus ring keys (, and .) remain for fine adjustment.
* **Depth of field** is thin-lens and physical: the circle of confusion follows focal length, f-number, focus distance and subject distance. The live viewfinder blurs by it; photographs get it from the lens-jittered sub-frames (the real aperture), not from a blur filter. Zooming keeps the focus distance, like a parfocal zoom, so a focused subject stays sharp while the depth of field narrows towards the long end.
* **Sharpening: none.** The composite pass's mild unsharp mask (on by default before) is off in the raised viewfinder, where it would hide a missed focus, and in every photograph, whose sharpness is only what the optics, the focus and the native pixels give. Photographs are rendered at their own size (1800 x 1200, 3000 x 2000, 3840 x 2560); none is upscaled.
* **HUD.** One reticle at the centre of the frame instead of nine points. The readout shows the focus distance and what the last F did ("MF  (F)", "MF focusing", "MF set", "MF no subject", "MF too close"); the side guide lists F and the fine-focus keys.
* **Metadata.** `Wildlens:FocusMode` = "Manual (one-shot focus on the reticle, F)", `Wildlens:FocusDistanceM`, `Wildlens:FocusConfirmed` (replaces `FocusLocked`).
* **Which animal a photograph is "of"** (the journal and the scoring) is decided from the finished frame, by the most visible pixels of an animal; the camera has no focus target.

Verification: `IMPLEMENTATION_AND_VERIFICATION.md` section 12.

--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.6 verbatim: WILDLENS_CLAUDE_SPEC\WILDLIFE_AND_ANIMATION.md -->

# WILDLENS — Wildlife, Behaviour, and Animation

## 1. Quality over species count

Choose a small roster of animals for which legally usable, technically sound models and animations are available. A single well-rigged animal with believable movement is more valuable than a dozen static models. Do not commit to a species until its asset, rig, animation clips, scale, and licence have been inspected.

## 2. Animal asset acceptance

Inspect:
- Anatomical proportions and silhouette.
- Mesh topology and deformation around shoulders, hips, neck, jaw, wings, legs, and joints.
- Texture quality and UV layout.
- Eye placement and facial features.
- Skeleton hierarchy and skin weights.
- Available clips, loop quality, transitions, root motion, and foot contact.
- Scale relative to the environment and other animals.
- Licence and redistribution rights for every included component.

Reject assets that are visually weak, unrigged when locomotion is essential, or legally ambiguous. Do not disguise an unsuitable asset with shader effects.

## 3. Animation system

Use skeletal animation for rigged characters. Support clip playback, blending, and controlled transitions. Add blend spaces for speed/direction only if the available clips support them. Decide deliberately between root-motion and in-place animation; do not mix them casually.

Avoid foot sliding, ground penetration, floating, abrupt pose snaps, and visibly synchronized loops. Use terrain-aware placement or modest inverse kinematics only if the rig and implementation justify it. Retargeting should be validated per species; a human-style generic retargeting assumption is not acceptable for quadrupeds, birds, or reptiles.

## 4. Behaviour model

Begin with a finite-state machine or compact behaviour tree. Do not create an elaborate AI framework. A useful initial state set may include:
- Idle/alert.
- Walk, trot, run, or species-appropriate locomotion.
- Feed/forage.
- Drink.
- Rest/sleep.
- Groom.
- Look/listen.
- Flee or retreat.
- Species-specific action such as perch, take-off, land, swim, or climb, where supported by assets.

Transitions should depend on timers, simple needs, nearby stimuli, terrain, and available animation clips. Make behaviour deterministic under a fixed seed where possible so bugs can be reproduced.

## 5. Perception and disturbance

Use a simple, transparent model for player proximity and disturbance. Animals may notice the player based on distance, visibility, noise, and approach direction. Responses can include alert posture, pause, movement away, or return to normal after the player retreats.

Do not imply advanced animal cognition. Keep the model understandable and tune it to produce readable, non-chaotic behaviour. Ethical distance should influence photography evaluation and expedition feedback. Do not reward chasing or cornering animals.

## 6. Habitat and activity

Spawn animals in plausible habitat zones and at sensible times. Avoid random placement in unsuitable terrain or inside obstacles. Time-of-day and weather may influence activity only where the behaviour is supported by reliable references and can be represented simply.

Predator-prey interactions, herd dynamics, flocking, migration, mating, and parent-offspring behaviour are expensive systems. Select at most one or two representative interactions if they materially improve the vertical slice and suitable assets exist. Do not promise a full ecosystem simulation.

## 7. Navigation and ground contact

Use a practical navigation method for the chosen terrain: authored paths, waypoint networks, simple steering, or navmesh/pathfinding as appropriate. Animals must not routinely walk through rocks, trees, water boundaries, or each other. Ensure terrain height and slope are considered. For a compact reserve, authored paths may be more reliable than a complex general solver.

## 8. Audio and life

If licensed audio is available, use species-appropriate calls and environmental sounds sparingly. Avoid looping the same call at obvious intervals. Spatialize sounds where practical and ensure sound events correspond to visible behaviour. Audio is a complement, not a substitute for animation quality.

## 9. Performance

Use distance-based update rates and animation LOD for distant animals. Cull animals outside relevant view/area, but avoid obvious pop-in. Keep a cap on active high-detail characters. Profile skinning, draw calls, shadows, and animation updates. Distant animals can use cheaper animation or impostors if the transition is visually acceptable.

## 10. Behaviour and animation QA

Test each selected species in a repeatable scene:
- Idle and alert transitions.
- Locomotion at multiple speeds.
- Start/stop and direction changes.
- Feeding/resting or one species-specific action.
- Response to player approach and retreat.
- Terrain slopes and obstacles.
- Close-up inspection for deformation, eyes, foot contact, and clipping.
- Distance/LOD transition.

A species is not “implemented” merely because its model appears in the scene. It must exhibit the minimum behaviours promised for the vertical slice and pass these checks.


## 11. Species behaviour as implemented (Sprint 2 and Sprint 3, recorded 2026-11-15)

**Original requirement (sections 4–5 above):** a small finite-state machine, a transparent disturbance model, readable and reproducible reactions. **What exists now:** the shared disturbance meter (distance, player speed, scent downwind, line of sight, view angle; `wildlife/perception.{hpp,cpp}`) feeds a per-species `BehaviourProfile` and a pure decision step `brainStep` (`wildlife/behaviour.{hpp,cpp}`, no GL, no assets, unit-tested). The Brain has five modes (calm, watching, withdrawing, fleeing, recovering); `wildlife.cpp` maps them onto the animation-driving states. Profiles hold the meter thresholds (alert, withdraw, flee, calm), withdraw gait and speed, flight speed, acceleration and escape distance, zigzag, minimum dwell, alert hold, recovery time and head-turn weight. Every number is **gameplay tuning informed by general natural-history descriptions, not field-study data**; the in-game note still says behaviour is a simplified approximation.

| Species | Style | Reaction (walking approach from 60–150 m, then retreat) | Status |
|---|---|---|---|
| Red deer (stag, hind, calf) | watch, walk off, run, stop and look back; herd flees together | noticed at 97 m, walks off from 92 m, runs from 89 m for 68 m at 8 m/s, calm 17 s after the retreat starts | Sprint 2, verified in engine (`species`) |
| Mountain hare | freeze, zigzag burst, short run, long freeze | never walks away; bolts at 15 m, 60 m at 9 m/s | Sprint 2, verified |
| Red fox | stop and study, trot away watching, run only if pressed | studies from 44 m, trots off repeatedly, runs only if sprinted at | Sprint 2, verified |
| **Grey heron** | stand tall, wade away through the shallows, fly only when pressed, land in other shallows | watches from 40 m, wades off from 35 m at 0.55 m/s, takes off at 32 m, flies 78–104 m to a landing place chosen in shallows, 16–19 s on guard | Sprint 3, verified in engine (`birds`) |
| **Mallard** (flock of six) | the flock watches together, swims off together, flushes together, settles together | wariness shared at 85 % between mates; a walker is noticed at 47 m, the flock swims off from 43 m and all six take off within 0.03 s at 41 m, fly about 100 m and all land within 2 s; followers keep station beside the leader on the water | Sprint 3, verified |
| **Ptarmigan** | sits tight: freeze, creep off, burst only when almost trodden on | noticed at 15 m, creeps from 13 m (0.45 m/s), flies from 9 m for 45–62 m, 15–17 s frozen afterwards; crouched it goes up only at about 6 m | Sprint 3, verified |

**Design points of the three new species.** (1) Flyers use the existing `TakeOff`, `Fly`, `Land` states, entered from the Brain's *fleeing* mode and left when it leaves that mode. (2) The landing place is chosen at take-off in the species' own ground (shallows for the heron, open water for ducks, open hillside for the ptarmigan), a little short of the Brain's escape distance, and a bird that finds itself over unsuitable ground when the Brain ends the flight glides on to that place instead of landing there. (3) A flock shares alarm (`sharedAlarmLevel`) and flushes together (`joinsFlush`: a mate that took off within the last 1.5 s pulls in birds that are still on the water, but never birds that are already flying or recovering, so a flock does not lift off again as its members land); the flock leader holds one landing place for everyone. (4) Herons stop wading where the water is deeper than 0.5 m; ducks never leave the water (a step onto the bank is undone). (5) The mallard spawn was changed: the original raft sat in 16 m deep water about 330 m from any ground a walker can stand on (so the flock could never be approached) and, because the placement search failed, all six ducks started on one point; they now start loosely spread on open water with a wadable shore 10–34 m away.

**Checks that passed** (unit tests, 1,934 checks; `birds` and `mammals` scenarios, three species × three gaits each, the birds run twice with identical state logs): over every animal on every frame there was no animal floating more than 0.35 m above its support or sunk more than 0.35 m into it, none outside the reserve, no heron deeper than 0.6 m, no duck on land, none inside an obstacle; the same checks for the red deer hind, mountain hare and fox found one Sprint 1/2 defect, fixed in Sprint 3 (a hind sprinting downhill floated up to 0.4 m for four frames because the body followed the ground too slowly; a running animal now follows at 30 /s instead of 10 /s); the pure flock model has six birds take off within 0.03 s coupled, whereas uncoupled only three of six ever fly when the walker stops after the first take-off. Screenshots of each stage are in `evidence/overnight/birds/`.

**Not claimed / known limits.** Foot sliding and wing animation were measured only through the playback-rate rule (rate matched to speed), not inspected frame by frame; the ptarmigan's creep covers about 1.5 m of the approach before the burst; ptarmigan are four individuals, not a flock (each reacts to the walker on its own meter); the mallard's flight and landing do not model wing-down glide or a splash; a heron or duck cannot be flushed when no suitable landing ground exists within reach (it flies to another bird of its species); herons do not hunt. The red deer remain `demo-only` in the asset manifest (provenance of the individual deer meshes not itemised upstream); a replacement hero deer (rigged, 20–60 k triangles, 2–4 K textures with eye and antler detail, real fur cards or strands, a clean licence) is the single largest visual gain available.


## 12. The safari species after 2026-11-17

* **The lion was removed**: its model, textures, behaviour profile ("Confident" reaction style, the big-cat activity pattern and the scent behaviour), spawn area and map marker, objective, journal entry, call profile and the five recordings (`assets/audio`), the manifest and credit rows, the cooker and audio-cooker entries, the scenarios and the tests. The files that were deleted are listed with sizes and hashes in `lion_removal_manifest.csv` and kept outside the project (`D:\wl_archive\pre_wildlife_upgrade`). The species list is now ten: the eight Highland species, the elephant and the zebra.
* **Elephant.** The procedural model was replaced by "Rigged African Elephant Bull" by AnimalAnimator.com (CC BY 4.0): 77,768 triangles (85,704 with the eyes), a 107-joint anatomical skeleton (trunk in 16 segments plus finger tips, ears, jaw, brows, soft-tissue helper joints), 8K colour and 4K normal and roughness maps (cooked to 4096 and 2048), and animations built from published studies of elephant locomotion (idle 10 s, walk 3.6 s with a measured stance-foot speed of 1.23 m/s, run 1.7 s, eating 10 s). Three levels of detail (85.7k, 30k and 10k triangles). The group is a cow, a young animal and a calf, scaled 0.82, 0.68 and 0.40 from the bull's real size (3.4 m). The runtime measures foot speed on the named foot pads only (the trunk-tip joints swing and would spoil it).
* **Zebra.** The procedural model was replaced by a body made from a photograph of a mounted plains zebra (Equus burchelli, Auckland Museum accession LM392, CC BY 2.0): its side-on silhouette is inflated into a rounded solid (torso with neck, head, mane and tail; four legs, built once per pair and placed left and right of the midline so that each leg moves on its own; two ears), and the specimen's own coat, stripes, eye and nostril are the colour map (plinth, label and tape retouched out). The 23-joint skeleton, the two-bone leg IK and the five clips are the project's code; the grazing clip was re-solved for this neck. Levels of detail 70.5k, 16.2k and 4.4k triangles. `tools/zebra` rebuilds it, bit for bit, from the photograph.
* **Limits, stated plainly.** The zebra's body is an inflated silhouette: its shape is plausible and its coat is real, but the muscle relief of a modelled animal is absent, and the near and far legs share one photographed coat (mirrored). The elephant is a bull scaled down for a cow and her young; its tusks are a bull's. Neither model has been checked by a person at the keyboard.

--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.7 verbatim: WILDLENS_CLAUDE_SPEC\RESEARCH_AND_ASSETS.md -->

# WILDLENS — Research, Asset Discovery, and Rights

## 1. Purpose

This file governs external research and the selection of assets. Research must reduce implementation risk, not become an endless browsing exercise. Search for assets that can actually be integrated into a native C++/OpenGL application and legally included in the intended distribution.

## 2. Research sequence

Research these categories in order of importance to the vertical slice:
1. Candidate animal models, including rigging and animation clips.
2. Environment assets: terrain, rocks, trees, grass, plants, water, and ground materials.
3. Photographic reference for species appearance, habitat, behaviour, and lighting.
4. Audio: calls, ambience, wind, water, footsteps, and vehicle sounds if applicable.
5. Vehicle models and usable mechanical/animation assets, only if a vehicle is in scope.
6. Technical references for rendering, animation, camera optics, and performance.

Use targeted queries. Prefer official asset pages and licence texts over search-result snippets, reposts, or forum claims. Record the date checked. Do not spend large amounts of cloud-agent tokens repeatedly searching the same sources; consolidate findings and stop when the evidence is sufficient to make a scope decision.

## 3. Asset categories must not be confused

- **Reference photograph:** useful for visual study or an in-game field-guide panel if licensed. It is not a 3D animal.
- **Texture/material:** may be used on a suitable mesh if the licence permits it. It does not supply anatomy, topology, rigging, or animation.
- **Static 3D model:** can be rendered but may not support locomotion or behaviour.
- **Rigged model:** has a skeleton but may still lack usable animation clips.
- **Animated asset:** must be inspected for clip quality, transitions, root motion, scale, and suitability.
- **Audio recording:** has its own rights and attribution requirements; rights to an image do not grant rights to an associated sound.
- **Dataset:** dataset access and licence do not automatically grant rights to redistribute individual media files.

Do not describe a photographic reference as an “authentic 3D asset,” or a static model as a fully animated animal.

## 4. Candidate source families

Investigate sources such as Smithsonian Open Access, Wikimedia Commons, government wildlife agencies and national parks, iNaturalist, GBIF, OBIS, public-domain repositories, reputable 3D asset libraries, and creator-hosted asset pages. These are discovery routes, not blanket endorsements. Terms vary by item, contributor, jurisdiction, and asset component.

National Geographic and other editorial photography outlets should be treated as reference sources unless an explicit licence or permission authorizes the intended use. Cornell Macaulay Library recordings and media are not automatically free to redistribute. Government-produced material is not automatically public domain in every country or for every contributor. Verify the individual item.

## 5. Rights verification checklist

For every asset considered for inclusion, establish:
- Exact asset title and creator/rightsholder.
- Canonical source page and direct download location.
- Date accessed and version.
- Exact licence name and link to the licence or permission.
- Whether commercial use is allowed, if relevant to intended distribution.
- Whether modification, conversion, and redistribution are allowed.
- Attribution wording and placement requirements.
- Share-alike or other downstream obligations.
- Rights for every embedded texture, animation, sound, and dependency.
- Whether the source page's terms impose additional restrictions.
- Whether the asset can legally be bundled with the project.

CC0 and verified public-domain assets are generally easiest. CC BY can be usable with correct attribution. CC BY-SA needs compatibility review. Non-commercial terms are not suitable for a project that may later be distributed commercially. “Free download,” “royalty-free,” or “free for personal use” is not enough evidence. If terms are unclear, classify the asset as **UNVERIFIED — DO NOT SHIP**.

Do not bypass login requirements, paywalls, download restrictions, robots rules, or rate limits. Do not use leaked, pirated, or ripped game assets.

## 6. Technical quality gate

For each 3D candidate inspect:
- File format and import path (prefer glTF 2.0 where practical).
- Mesh quality, topology, scale, orientation, and polygon count.
- Texture maps, resolution, UV quality, material definitions, and texture licence.
- Skeleton structure, skin weights, animation clips, root motion, and transition quality.
- Whether the model includes eyes, mouth/beak, claws/feet, feathers/fur, and other visually important features.
- Whether LODs exist or can be produced within budget.
- File size, memory footprint, and expected draw-call cost.
- Whether the asset can be used without a proprietary runtime or editor.

For vegetation and terrain assets inspect tiling, scale, pivots, LODs, wind support, material maps, and repetition risk. For audio inspect format, sample rate, loop points, channel count, and licence.

## 7. Resolution and performance

Do not demand 4K textures everywhere. Select resolution based on camera distance, projected size, texel density, and memory budget. Use mipmaps and GPU texture compression where supported. Stream or unload assets by region/distance when useful. Close-up hero assets may justify 4K; background foliage usually does not. Keep an eye on the 6 GB VRAM reference budget.

## 8. Evidence ledger

Maintain a concise asset table in this file or in a machine-readable manifest inside the project. Required fields:

| Field | Meaning |
|---|---|
| Asset ID / title | Stable internal identifier and exact title |
| Type | Animal, rig, animation, vegetation, terrain, audio, reference, vehicle |
| Creator | Credited creator/rightsholder |
| Source | Canonical item page |
| Licence | Exact licence and evidence URL |
| Attribution | Required text and placement |
| Modifications | Conversion, edits, retargeting, compression |
| Technical notes | Format, dimensions, polycount, rig/clips, file size |
| Local path | Where the asset is stored |
| Status | Approved, unverified, rejected, or replaced |

A manifest may be JSON/CSV as part of the application repository; it does not justify adding more Markdown specifications. Preserve source files and checksums when practical. Keep unverified items in a research quarantine outside the distributable build.

## 9. Research decision

Conclude research with a short evidence-based recommendation: selected biome, selected animal assets, environment asset plan, camera/vehicle dependencies, known gaps, estimated integration effort, and rejected alternatives. Explain why the chosen scope is the best achievable result under the time, hardware, licensing, and token budget. Stop researching once the decision is sufficiently supported; proceed to prototype.


## 10. Research decision (recorded 2026-11-08)

**Selected:** Glen Affric, Scottish Highlands (real terrain around Loch Beinn a' Mheadhoin, centred 57.272 N, 4.965 W), in late September.

**Why:** the only fully rigged, consistently scaled, multi-clip animal roster found free of login walls is the `dcramer/terra` set (red deer, fox, hare, heron, mallard, ptarmigan: Idle, Walk, Trot, Run, Eat, plus Strike, Dabble, Fly). It fits this biome exactly, and Poly Haven CC0 pines, rocks and ground layers fit it too. Glen Affric is genuine Caledonian pine and red deer country.

**Rejected:** a savanna using the Rukh3D elephant (28 clips, CC BY 4.0), because no comparable zebra or lion clips existed and the lion is CC BY-NC. Quaternius animals: complete but stylised. Sketchfab direct: requires login. Paid packs: outside the budget. Microsoft-exporter static animals in `ir-engine` assets: good meshes, no rigs.

**Authority conflict (CLAUDE.md s3):** the user first said licensing need not block good assets for a private college demo, then later asked for rights to be verified on every asset. The later, stricter instruction is followed for new assets. The ledger is `assets/manifest.csv`. Red deer rows are `demo-only`: the repository is MIT and THIRD_PARTY.md documents its Tripo creatures, but the three red deer models are not individually listed there. They suit the demo; clear them before public release.

**Real-world data:**
| Source | Use | Terms |
|---|---|---|
| Copernicus DEM GLO-30 tiles N57 W005, W006 | Terrain geometry, core and far ring | Free with attribution, registry.opendata.aws/copernicus-dem (checked 2026-11-08) |
| Sentinel-2 L2A TCI, S2A_30VUJ_20240918 (10 m, 4.35% cloud) | Surface colour, woodland and heather classification, loch shoreline | Copernicus Sentinel data notice: free, full, open (checked 2026-11-08) |

The satellite image colours the DEM's geometry. It is never treated as geometry. Baked sun shading is removed using DEM normals and the acquisition's sun position. Wildlife photographs are not used as models or textures.

**Resolution decision (measured, not assumed).** At 1080p and 60 degrees, a pixel at 1.7 m covers 1.8 mm; through a 400 mm lens a pixel at 60 m covers 3 mm. Ground layers at 2K over about 2.4 m give 1.2 mm per texel, already beyond screen density, so 4K to 16K ground textures would add VRAM and no visible detail. Rock at 2K over 14 m was 7 mm per texel, visibly soft: fixed by a finer close-range scale (3.5 mm). Satellite data has no real detail beyond 10 m, so it was not upsampled further. HDRIs were rejected: a captured sky cannot follow the sun or the weather, and the spec forbids an unrelated static sky. Sky and ambient come from one atmosphere model.

**Known gaps:** no recorded audio (all procedural, stylised, labelled as such). Animal meshes are about 4k source triangles with procedural rigs: smoothed by PN subdivision, but higher-quality rigged fauna remains the largest visual gain available.


## 11. Sources and licences added 2026-11-17

| Asset | Source | Licence | Used as |
|---|---|---|---|
| African elephant bull (model, rig, five animations, textures) | AnimalAnimator.com, "Rigged African Elephant Bull for Blender", release v3.0: https://github.com/animalanimator/african-elephant-rig-blender | CC BY 4.0. Credit: *African Elephant Bull 3D model by AnimalAnimator.com (https://animalanimator.com), licensed under CC BY 4.0.* | cooked unchanged in mesh, rig and animation (levels of detail, resampled textures, clips renamed, Attack not used) |
| Plains zebra photograph | "Equus burchelli" (LM392), Auckland Museum Collections, https://www.flickr.com/photos/aucklandmuseum_collections/48724342466/ (Wikimedia Commons: File:Equus burchelli (48724342466).jpg) | CC BY 2.0. Credit: *Equus burchelli (LM392) by Auckland Museum Collections, CC BY 2.0.* | the silhouette and the coat of the zebra's body (cropped, retouched, resampled); the 3D shape, skeleton, weights and animation are the project's |

The credits are in `assets/models/CREDITS.md`, in the asset manifest, and in the field journal's entries for both animals. The licence text, README and citation of the elephant are in `assets_src/animals/sources/`; the zebra's photograph and its credit are in `assets_src/animals/zebra/sources/`.

**Considered and not used.** Photographic or scanned rigged zebras and elephants were searched for among CC0 and CC-BY sources (Smithsonian 3D, Poly Haven, Objaverse, GitHub, Wikimedia Commons): no rigged realistic zebra is freely available; the elephant above is the exception. An image-to-3D generator hosted by a third party could have produced a textured zebra from the photograph, but it would have meant sending the photograph to that service and was not done without the project owner's decision. The lion's source recordings and model are removed from the project (see `lion_removal_manifest.csv`).

--------------------------------------------------------------------------------------------------------------------------------------------

<!-- II.8 verbatim: WILDLENS_CLAUDE_SPEC\IMPLEMENTATION_AND_VERIFICATION.md -->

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


## 10. Verification record after Sprint 2 and Sprint 3 (recorded 2026-11-15)

This section replaces the stale parts of sections 2–4 where they disagree: the playable area is the 2 km × 2 km reserve (`ENGINE_ARCHITECTURE.md` section 13), the reference measurements below were made on an **Intel UHD Graphics laptop (i5-10210U, 24 EU)**, not the RTX 4050, and the verified compiler is GCC 16.2 (portable, outside the project). **No MSVC build has been run since 2026-11-08.**

**Automated checks** (`tools/run_sprint3_regression.ps1`; every scenario is scripted, deterministic and ignores the physical keyboard and mouse): the final run on the final executable passed **16 of 16** checks (`evidence/overnight/final/regression/summary.txt`), and the deer, hare and fox reaction lines are identical to those measured at the start of the night.

| Check | Result |
|---|---|
| Unit tests (`wl_tests`) | **1,934 checks, 0 failures** (1,452 original + 401 Sprint 2 + 14 PNG metadata + 67 heron / mallard / ptarmigan, shared alarm, flush rule, flock coherence) |
| Behaviour scenario × 3, species × 2, birds × 2 | state logs identical between runs |
| Traversal, edges, reserve containment | 6/6 objectives reached, 4/4 edges held, no animal outside the reserve on any logged step |
| Tracking marker follows a fleeing animal | 3,600 frames, 0 errors (0.0001 m, 0.00007°) |
| Navigation UI (`navverify`) | 18/18: T, N, X, M; clicks on animal markers and objective rows through the real hit-testing; distance and bearing equal independent calculations; resize with the map open; unavailable animal refused |
| Wildlife approaches | deer, hare, fox (Sprint 2) and heron, mallard flock, ptarmigan (Sprint 3), three gaits each: reactions as in `WILDLIFE_AND_ANIMATION.md` section 11; 0 floating / buried / out-of-reserve / deep-wading / duck-on-land / obstacle frames |
| Photography (`phototest`) | three sizes decode at their dimensions with 24 metadata chunks; invalid size, cancel, resize during capture, review screen and tiled-vs-single comparison pass (`PHOTOGRAPHY_AND_GAMEPLAY.md` section 12) |

**What was not verified.** No person has played the build: real keyboard and mouse input outside `--auto`, physical key isolation and the feel of the controls are untested. The MSVC build is untested. Behaviour distances, speeds and times are gameplay tuning. The Intel driver explanation for the Sprint 2 joint-index defect is inferred from the fix. Only one GPU was available.

**Performance on the Intel UHD** (1920 × 1080 window, which this machine shrinks to 1920 × 1055; scripted 18 s walk toward the loch; `tools/run_perf_ab.ps1` interleaves variants so the machine's ±30 % drift hits each equally; evidence in `evidence/overnight/performance/`):

| Measurement (same session, interleaved, 3 rounds each unless stated) | Internal resolution | Frame mean | Real fps | GPU p50 | p95 frame |
|---|---|---|---|---|---|
| Sprint 2 reference, Low (earlier session, apps running) | 1280 × 703 | 85 ms | 11.7 | 60 ms | 111 ms |
| Low, CPU waits for the previous frame (the Sprint 1/2 loop) | 1280 × 703 | 54.9–59.7 ms | 16.7–18.2 | 35–41 ms | 76–79 ms |
| Low, two-frame fence (CPU and GPU overlap) | 1280 × 703 | 41.2–45.7 ms | 21.9–24.3 | 35–40 ms | 51–57 ms |
| Low at 0.5 render scale (`--render-scale 0.5`) | 960 × 528 | 35.4–36.7 ms | 27.2–28.2 | 29–30 ms | 46–49 ms |
| **Extra Low** (`--extra-low`: 0.5 scale, shorter LODs, thinner grass) | 960 × 528 | **30.6–32.4 ms** | **30.9–32.7** | 24–25 ms | 42–45 ms |

Extra Low is the first configuration that **averages 30 actual frames per second in a 1080p window** on this machine, with these disclosures: it renders at half resolution per axis and upsamples (visibly softer), uses shorter LODs and much thinner grass, p50 frame time is 28–30 ms but about 5 % of frames take 42–45 ms or more, and the figure holds for the scripted 18 s walk toward the loch in golden evening light, not for every view. The fps shown is the real frame time (the counter was fixed in Sprint 2); nothing was inflated. High and Medium were not re-measured and were not optimised in Sprint 3 (High was 3–4 fps in Sprint 2, see `sprint2.md`).

What the work was and was not worth (same-session A/B, `evidence/overnight/performance/ab1_low1080`, `ab2_overlap_low1080`, `ab3_presets_1080`):
- **The biggest single gain was not a render change.** The frame loop waited for the GPU to finish the previous frame before starting CPU work, so the CPU's 12–15 ms and the GPU's 35–40 ms added up. Letting the CPU run one frame ahead (a two-frame fence; costs one frame of input latency) cut Low from a mean of 57 ms to 42 ms (−27 %) with an identical picture. `WL_OPT_OFF=overlap` restores the old wait for comparison.
- The Low-only shading trims (6 instead of 12 shadow-filter taps, one cloud-shadow octave, reuse of the irradiance fetch for rough surfaces, terrain keeping layers with at least 10 % weight and a single colour sample, terrain shadows only in the nearest cascade) are worth only about 2–3 ms of GPU time (5–6 %), inside the run-to-run noise of ±1.5 ms for each switch. They are kept because they cost nothing visible at Low but are not what delivers the result.
- Half the pixels is worth about 7 ms of GPU time at Low; the remaining Extra Low trims (shorter LODs, 0.12 grass density) are worth about 5 ms more. The per-pass medians at Extra Low are shadow 5.1–5.6 ms, depth prepass 3.7–3.9, opaque colour 10.5, water 0.3, post-processing 4.1: the opaque pass (terrain, trees, grass shading) is still the largest at about 44 % of GPU time.
- **To reach 30 fps at higher internal resolution (for example Low at 1280 × 703) the opaque pass would have to roughly halve** (terrain material cost at distance, grass vertex work: each grass vertex fetches the height field four times and the mask and a noise map, and every blade fragment is fully lit), post-processing at window resolution (6 ms) would need a half-resolution bloom, and the CPU's p95 of 25 ms (culling and instance gathering) would need to drop. None of that was done.
- Absolute numbers on this machine vary by about ±30 % between sessions (the unmodified Low path measured 41 ms of GPU time in this session against 60 ms in Sprint 2), so only the same-session comparisons above mean anything.

## 11. Verification record: fixed daylight and slimmed project (recorded 2026-11-15)

**Scope.** The time of day was removed (one fixed daylight, weather kept as a separate choice), the project folder was slimmed with hash-verified steps, and the result was rebuilt from scratch and tested. Full detail: `daylight_only_report.md`, `project_size_reduction_report.md`, `final_build_report.md`, `final_regression_report.md`, `final_checkpoint.md`, `cleanup_manifest.csv`.

**Automated checks** (`tools/run_daylight_regression.ps1`, scripted and input-isolated, GCC build): two complete runs, one before and one after the clean-up, each **28 of 28 PASS** with the three-size photography test (`evidence/daylight_slimming/regression_pre_cleanup/`, `regression_final/`). The 16 checks of the Sprint 3 regression are all repeated; the new ones cover the fixed sun (`--auto daylight`: identical in every weather and after 3 simulated hours), all eight species loading, audio device start, the four graphics presets, native 1800 x 1200, 3000 x 2000 and 3840 x 2560 photographs with `Wildlens:Lighting` metadata, and the relocated source scan. Unit tests: 1,981 checks, 0 failures (1,934 before). The behaviour and species hashes are unchanged from the Sprint 3 final run (`5FDB402B3C7C26A3`, `3D3BC4ED83770207`): the lighting change did not alter animal behaviour.

**Visual equivalence after the clean-up.** Three of the four photographs of the final regression are pixel-identical to those taken before the clean-up; the fourth differs in 3 of 18 million bytes by at most 2 levels. Screenshots that show water, rain or animation differ between two runs of one executable by the same amount as between the two builds, so the clean-up changed nothing measurable. Evidence: `evidence/daylight_slimming/relocation_test/pixel_compare_*.csv`.

**Performance in the fixed daylight** (same-session A/B with `tools/run_perf_compare.ps1`, scripted 20 s walk toward the loch, 1920 x 1080 window, real frame times; evidence in `evidence/daylight_slimming/performance*/`). The golden-evening Sprint 3 build against the daylight build, two interleaved rounds per preset:

| Preset (internal resolution) | Sprint 3 frame / fps | Daylight frame / fps | Shadow pass |
|---|---|---|---|
| Low (1280 x 703) | 59.98 ms / 16.7 | 55.50 ms / 18.0 | 6.8 to 3.1 ms |
| Medium (1632 x 897) | 172.4 ms / 5.8 | 147.4 ms / 6.8 | 26.0 to 13.6 ms |
| High (1920 x 1055) | 266.4 ms / 3.8 | 222.2 ms / 4.5 | 58.9 to 25.9 ms |

The higher sun shortens the shadow-caster volume, so the shadow pass takes roughly half the time at every preset and Low, Medium and High are 7 to 17 percent faster. **Extra Low is the integrated-GPU preset and the 30 fps target was not met in this session by either build:** over six interleaved rounds the Sprint 3 build measured 24.3 fps and the daylight build 23.7 fps (individual runs 19.9 to 29.9 fps; the two builds are equal within the noise). The earlier "31 to 33 fps" figure was not reproduced for the very same Sprint 3 executable today, which is the documented drift of this machine (about +-30 percent between sessions), not an effect of the daylight change. The 30 fps claim therefore stands as "reached once, not reproducible on demand".

**Not verified:** MSVC build; any second GPU; a human play-through with a real keyboard and mouse; how the scene looks to a person (the daylight look was judged from screenshots only); audio beyond the device starting.


--------------------------------------------------------------------------------------------------------------------------------------------

# PART III — EVIDENCE INDEX AND TOOL NOTES (verbatim)

> Image evidence of the completed sprints (evidence\safari, overnight, sprint2, sprint4, daylight_slimming, audit_s1, flow, qa, photos) was moved to D:\wl_archive\cleanup2\evidence\... in clean-up 2 (same relative paths); the logs, summaries and csv files stayed. Paths below that name a PNG now refer to the archive.

<!-- III verbatim: evidence\EVIDENCE_INDEX.md -->

# Evidence index (written 2026-11-15, after the slimming)

Reports (`sprint1.md`, `sprint2.md`, `overnight_report.md`, ...) name evidence by folder. This index says what is where now. Nothing was renamed. Only two kinds of change were made to evidence, both hash-verified and logged in `evidence/daylight_slimming/cleanup_log.csv`:

1. **Byte-identical images removed** (66 files). The reports may still name the removed path; `evidence/daylight_slimming/removed_duplicates_index.csv` maps every removed path to the copy that stays (`RemovedPath`, `CanonicalPath`, `Sha256`, `Bytes`). Typical cases: `evidence/overnight/build/baseline/...` is the same picture as `evidence/sprint2/final/...`; `evidence/photos/*.png` are the owner's `photos/*.png`; run 2 and run 3 of a determinism test have the same screenshots as run 1 (the state logs, which prove the identity by hash, were all kept).
2. **Diagnostic experiment frames archived** (54 files, 223.7 MB) out of `evidence/sprint2/s2-01_diag/exp*/` to `D:\wl_archive\evidence_sprint2_s2-01_diag\` (same relative layout). In the project the folder keeps every log and text file, the four top-level `qa_stag_*.png`, and two representative frames: `expFixA_packed_uint_still_mangled/qa_stag_pose.png` (the stag still collapsed into a mangled mesh while the joint indices were still read as integers) and `expFloat_joint_attr/qa_stag_pose.png` (the fix: joint indices fetched as floats). The experiment sequence and its numbers are in `sprint2.md` section 4.

| Folder | Content |
|---|---|
| `audit_s1/`, `flow/`, `qa/`, `photos/` (now empty of duplicates), loose `*.png` | Sprint 1 audit and early evidence |
| `sprint2/` | Sprint 2: `s2-01_before/after` (invisible-animal bug and fix), `s2-01_diag` (logs, representative frames), `s2-02 ... s2-06`, `final/` (final Sprint 2 build) |
| `overnight/` | Sprint 2.1 and Sprint 3: `build/baseline`, `s21_verification`, `photo_capture/run1,run2,compare`, `birds`, `mammals`, `performance`, `final/regression`, `final/inventory` |
| `daylight_slimming/` | this task: `inventory_before/`, `inventory_after/`, `screens_before/`, `screens_after/`, `daylight_test/`, `regression_pre_cleanup/`, `regression_final/`, `performance/`, `relocation_test/`, `cleanup_log.csv`, `cleanup_plan.csv`, `removed_duplicates_index.csv` |

The archive folder `D:\wl_archive\` is outside the project and is on the same drive: it reduces the project folder, not the disk usage. Its contents are listed with hashes in `cleanup_manifest.csv` (column "Backup location") and `D:\wl_archive\ARCHIVE_MANIFEST.csv`.

## This task's own evidence (`daylight_slimming/`), and what was kept in the project

The task produced 663 MB of evidence, mostly PNG. To keep it from undoing the slimming, the same rules were applied to it (`tools/slim_new_evidence.ps1`, log `daylight_slimming/new_evidence_cleanup_log.csv`): 105 byte-identical PNG duplicates were removed (176.9 MB, mapped in `removed_duplicates_index.csv`), and 72 further scenario PNGs (about 215 MB) were moved to `D:\wl_archive\evidence_daylight_*` with hash verification (listed in `D:\wl_archive\ARCHIVE_MANIFEST.csv`, copy in `daylight_slimming/archive_manifest_copy.csv`).

| Folder | In the project | Archived |
|---|---|---|
| `screens_before/`, `screens_after/` | all (the before/after pictures of menu, landscape, wildlife, viewfinder, photographs) | none |
| `daylight_test/run1/` | the scenario log and the six weather pictures | none |
| `regression_final/` | `summary.csv/txt`, all logs and state logs, the evidence shots in the three weathers, the daylight pictures, the three photographs at 1800 x 1200, 3000 x 2000, 3840 x 2560 | the bird, flow, preset, navigation and behaviour screenshots and the second 3000 x 2000 photograph (`evidence_daylight_regression_final_*`) |
| `regression_pre_cleanup/` | `summary.csv/txt`, all logs and state logs | all of its screenshots and photographs (`evidence_daylight_regression_pre_cleanup`) |
| `repeat_check/` | the log | its screenshots (`evidence_daylight_repeat_check`) |
| `relocation_test/` | the recook hash table, the pixel-comparison tables (before/after the clean-up, and the same executable run twice) | none |
| `performance/`, `performance_extralow_x4/` | every run's raw numbers and logs | none |
| `inventory_before/`, `inventory_after/` | every file with size and SHA-256, summaries, largest files, extensions, duplicates | none |

Rows in `regression_*/summary.csv` that say "N screenshots" describe what the run produced; where those screenshots are archived, the path above says where.

## evidence/wildlife_focus (2026-11-17: lion removed, elephant and zebra replaced, manual one-shot focus)

| Folder | What it holds |
|---|---|
| `regression_final/` | the full regression of the shipped build: `summary.txt/csv`, every scenario's log and state log, the three-size photographs |
| `focustest/` | the focus test's log and screenshots (`f01` before F, `f02` after F, `f03` 100 mm, `f04` focused on the ground, `f05` focused far) and its photographs at 1800 x 1200, 3000 x 2000 and 3840 x 2560, taken at one instant with the focus on the stag, far away and on the ground |
| `shots_v1/` | photographs of the new elephant and the *old procedural zebra* (the "before") and a red deer stag for comparison |
| `shots_final/` | the same shoot with the new elephant and the photograph-based zebra |
| `zebrapose_v4/` | the zebra frozen at moments of each clip (idle, graze, walk, trot, gallop), side-on |
| `evidence/` | the standard evidence scenario with F focus (viewfinder at 400 mm and 600 mm, photographs, the three weathers) |
| `safari/` | the safari scenario after the changes (18 checks) with screenshots of the elephants |
| `performance*/` | speed against the daylight build |
| `regression_interim_stopped/` | an earlier regression run that was stopped on purpose when the zebra changed; not a result |

<!-- III verbatim: tools\zebra\README.md -->

# tools/zebra: the plains zebra's body from a museum photograph

The zebra is made, not drawn: `prepare_photo.py` cleans the photograph and finds the silhouette; `zebra_mesh.py` splits it into a torso zone
(back, neck, head, mane, tail), the legs and the ears and inflates each into a rounded solid (a Poisson inflation, thickness scaled so thin
parts come out round and the barrel about 0.7 as wide as it is deep); `finish_zebra.py` places the legs and ears left and right of the
midline, computes the skin weights for the 23-joint skeleton, retouches the photograph (label and tape inpainted, a light evening-out of the
studio shading) into the colour map, and writes the files the cooker reads. `make_zebra.ps1` runs it; the result is deterministic.
`build_mesh.py` holds the mesh builder and a point-splat previewer used while developing.

Source: "Equus burchelli" (LM392), Auckland Museum Collections, CC BY 2.0. See assets/models/CREDITS.md.
Needs Python with numpy, scipy, pillow and opencv-python-headless.


--------------------------------------------------------------------------------------------------------------------------------------------

# PART IV — CHECKPOINTS AND REPORTS (verbatim; where an older one disagrees with Part I, Part I wins)

<!-- IV verbatim: safari_checkpoint.md -->

> **Superseded on 2026-11-17 by wildlife_focus_checkpoint.md** (lion removed, elephant and zebra replaced, manual one-shot focus). This file records the state after the safari repair.

# Safari checkpoint (authoritative current state), 2026-11-17

Supersedes `final_checkpoint.md` (state of 2026-11-15). Nothing is running. The safari sprint had been cut off in the middle of a fix; this checkpoint records what was broken, what was repaired, and what is verified.

## 1. What is true now

* **Executable:** `build_safari_gcc\wildlens.exe` (GCC 16.2, **not MSVC**), SHA-256 `3E138016F5DF77B17713D852E4C9990AF118DB8BD1D8B7276E8F8B672F781419`, with `wl_tests.exe`, `wl_cook.exe`, `SHA256.txt`. It is the exact file the final regression ran (`D:\wl_build\safari_final\`). The previous copy (built 12:20, before the HUD change and the later fixes) is kept as `wildlens_before_final_fix_1220.exe` for rollback.
* **Content of the sprint:** 11 species (the original 8 plus elephant, lion, zebra, all procedural, "project original work" in `assets\manifest.csv`; red deer still `demo-only`), 37 animals at start (26 original + 3 elephants, 2 lions, 6 zebras); walking 2.5 m/s and sprint (Shift+W) 6.5 m/s (were 1.75 and 4.4); reduced detection distances (animals let you come closer before reacting); proximity wildlife audio (33 clips) with a global mute (K and a speaker button); a Controls panel (H); finding animals (nearby list, G key, map markers).
* **Tests:** 7,705 unit checks, 0 failures. Full regression `tools\run_safari_regression.ps1 -IncludePhotoTest -CheckArchive` on the final exe: `evidence/safari/regression_final/` (47 min): **39 of 40 PASS**. The one FAIL is a counting bug in the script, not in the game (see 2.5); both checks it touches were re-evaluated on the saved logs and pass (`recheck_safarispecies.txt`). The full regression was **not** re-run after the script fix.
* The owner's `wildlens.log` is restored (hash `A10487A74223152C...`). Real start-up (no `--auto`) was tried once: window "WILDLENS" opens, is not responding for about 2 s while loading, then responds; about 1.2 GB working set at the menu; closes cleanly (exit 0); no ERROR or warning line.

## 2. What was broken when this session started, and what was done

1. **The source did not compile** (`src/main.cpp`, lambda in `speciesScript` used `landApproach` without capturing it). Fixed (capture added). Clean build.
2. **The new `flockflush` scenario never worked.** It asked for a standing place 12 m from the lead duck; the loch is too deep there, so `placeAt` returned 0 and the player never moved (0 of 6 ducks took off). Rewritten in `src/scenarios_safari.inl`: it finds the nearest legal standing place (42 m from the flock), lets the whole flock drift in to 14 m, and checks the flush: 6 of 6 take off, first after 1.3 s, spread 0.03 s. Its "within 0.5 s" check also passed when nothing took off; that is fixed.
3. **Earlier regression (13:11) had two FAILs** (`evidence/safari/regression/`, kept as the record): (a) the Mallard "flush on a walking approach" check, obsolete since the detection retune (a walker no longer gets inside the flee radius), replaced by two checks (walking approach: the flock watches and keeps its distance; `flockflush`: the flush itself); (b) the elephant never noticed the photographer in 3 of 9 approach runs (start 150 m away was not walkable). The `landApproach` start (straight, dry, obstacle-free walk) fixes it: all 9 runs alert, at 15 to 56 m.
4. The owner's `wildlens.log` had been overwritten by a scripted run; restored from `backup_pre_sprint2\wildlens.log`.
5. **Regression script bug:** `'SPECIES '` also matched the new "SPECIES <name> starts N m away" lines (18 instead of 9). Pattern corrected in `tools\run_safari_regression.ps1`.
6. The shipped build was stale; refreshed (section 1).

## 3. Open items and honest limits

1. **No one has played it.** Real keyboard and mouse, the look of the game, the audio by ear: unverified. Only the start-up path was tried by a script.
2. **MSVC build** (`cmake --preset vs2022`) never run for this source.
3. **One GPU only** (Intel UHD 30.0.101.3111). The 30 fps target on Extra Low was not reliably met before this sprint (about 24 fps in the 2026-11-15 session); see section 4 for this session's numbers.
4. **Ducks cannot be flushed on foot any more:** the nearest legal standing place to the mallard flock is 42 m away, their flee radius is 16.5 m. They watch (from about 38 m) and swim off. Consequence of the shorter detection distances, not a defect, but the take-off can only be seen when a flock drifts to the shore.
5. A loose check: `src/scenarios_safari.inl` (movetest, "it did reach the water's edge") tests `groundHeight < .5f` where its label says -0.5 m. The measured value is -0.70 m, so the stricter test would pass; left alone so the tested exe stays unchanged.
6. A stray photograph from a 16-11 test run is in `photos\` (`WILDLENS_0001_landscape_2.png`); not deleted (owner's folder).
7. Documentation: the specification files (`WILDLENS_CLAUDE_SPEC\`) do not describe the safari species, controls panel, movement speeds or detection retune yet.
8. The `WIN32_LEAN_AND_MEAN redefined` compiler warning in `main.cpp` existed before this sprint (only a warning; MSVC options have no `/WX`).

## 4. Speed (same session, interleaved, 1920 x 1080, 20 s scripted walk)

Two interleaved rounds (daylight build, safari build, ...), `tools\run_perf_compare.ps1`, evidence in `evidence/safari/performance_run2/`:

| Preset (internal size) | Daylight build | Safari build (final) |
|---|---|---|
| Extra Low (960 x 528) | 41.4 fps (runs 40.4, 42.3) | 41.1 fps (runs 41.0, 41.1) |
| Low (1280 x 703) | 30.2 fps (runs 30.2, 30.3) | 30.1 fps (runs 30.0, 30.2) |

The safari additions (three species, audio, UI) cost nothing measurable in frame time; the GPU time is identical and the CPU median is 1.4 ms (Extra Low) to 3.2 ms (Low) higher. This session's absolute numbers are higher than on 2026-11-15 (about 24 fps on Extra Low): the machine drifts by about +-30 % between sessions, and this is only two 20 s rounds, so **30 fps on Extra Low is still not a reliable claim**; only the comparison between the builds is meaningful. Medium and High were not measured.

## 5. Where things are

| What | Where |
|---|---|
| Final regression (this session) | `evidence/safari/regression_final/summary.txt`, `recheck_safarispecies.txt` |
| Earlier regression with the two FAILs | `evidence/safari/regression/summary.txt` |
| Quick checks of this session | `evidence/safari/recheck/` |
| Speed runs | `evidence/safari/performance_run2/` (the first attempt in `performance/` was interrupted and is incomplete) |
| Regression script | `tools\run_safari_regression.ps1` |
| Pre-safari source backup | `backup_pre_safari\` |
| Build scratch trees | `D:\wl_build\safari`, `D:\wl_build\safari_final` |


---

<!-- IV verbatim: final_checkpoint.md -->

# Final checkpoint (authoritative current state), 2026-11-15

Status: **the daylight-only and slimming task is complete. Nothing is running.** This replaces `overnight_checkpoint.md` and `RESUME_OVERNIGHT.md` as the document to start from.

## 1. What is true now

* **One fixed daylight.** The sun is at solar time 12:00, 27 September, Glen Affric: 30.2 degrees high, azimuth 179.9. No clock, no afternoon, dusk or night. Weather is a separate choice: **Clear, Misty, Overcast showers** (unchanged cloud, fog, rain, wind values). There never was a key for the time; none was removed. Details: `daylight_only_report.md`.
* **Executable:** `build_daylight_slim_gcc\wildlens.exe` (GCC 16.2, **not MSVC**), SHA-256 `087E3FEF9276AC913B55763C2F98DF2D277FEE0A84DB26F8D5EBFE27FBFF0340`, with `wl_tests.exe` and `wl_cook.exe` and `SHA256.txt`. Built from a clean configure of the slimmed project in 198 s. Earlier builds are kept for rollback: `build_sprint3_gcc\`, `build_sprint2_gcc\`, and the original MSVC tree in `build\`.
* **Tests:** 1,981 unit checks, 0 failures. Full regression `tools\run_daylight_regression.ps1 -IncludePhotoTest -CheckArchive`: **28 of 28 PASS** on the shipped build (`evidence/daylight_slimming/regression_final/`), and 28 of 28 on the same code before the clean-up (`regression_pre_cleanup/`). Three native photograph sizes verified: 1800 x 1200, 3000 x 2000, 3840 x 2560 (no downscaling).
* **Size:** 4,204 files and 2,828.6 MiB became 2,427 files and 1,703.1 MiB (-39.8 %; the original files alone occupy about 1,428 MiB, -49.5 %). Only 217.4 MiB was actually freed on disk; 1,183.1 MiB of originals and 226.8 MiB of this task's evidence sit in `D:\wl_archive` on the same drive. `project_size_reduction_report.md`, `cleanup_manifest.csv`.
* **The 905 MB pine source scan is not in the project any more.** It is in `D:\wl_archive\WILDLENS_assets_src\trees\pine_tree_01\pine_tree_01.bin`; `assets_src\EXTERNAL_SOURCES.txt` points the cooker at it; `assets_src\ARCHIVE_MANIFEST.csv` has its SHA-256. `powershell -File tools\archive_source.ps1 -Verify` checks it, `-Restore` brings it back. If `D:\wl_archive` disappears, trees cannot be recooked.

## 2. Rules to keep

* Do not modify `assets\`, `cache\`, `photos\`, the owner's `wildlens.log`, `sprint1.md`, `sprint2.md`, licence files. All verified unchanged by hash (`cleanup_manifest.csv`).
* Never run `wildlens.exe` without `--auto` in an unattended session (it opens an interactive window). Scripted runs overwrite `wildlens.log`; use `tools\run_overnight_scenario.ps1` or the regression script, which restore it from `backup_pre_sprint2\wildlens.log` (hash `A10487A74223152C...`).
* Windows locks a running exe: copy it to another name before a long background run.
* A recook is deterministic but does **not** reproduce the shipped `assets\` byte for byte (meshes and needle atlases differ; the shipped ones came from another cooker build). Recook into a scratch folder and compare before replacing anything.
* Red deer assets stay `demo-only`; no licence was changed.
* Never claim: MSVC (not built), a human play-test (none), a second GPU (none), 30 fps on Extra Low (see section 3).

## 3. Open items and honest limits

1. **No one has played it.** Real keyboard and mouse, the map clicks, the look of the daylight to a person, and audio by ear are unverified (the tests are scripted and input-isolated; audio is checked only by the device starting).
2. **MSVC build** (`cmake --preset vs2022`) never run for this source.
3. **Extra Low frame rate.** In this session the Sprint 3 and the daylight builds are equal (24.3 and 23.7 fps over six interleaved rounds, individual runs 19.9 to 29.9) at 1920 x 1080; the earlier 31 to 33 fps did not reproduce for either (machine drift, about +-30 %). The higher sun halves the shadow pass and makes Low, Medium and High 7 to 17 % faster. Target 30 fps at 1080p is **not met reliably**. Evidence: `evidence/daylight_slimming/performance*/`.
4. **Photograph times** were 5 to 15 % above the overnight figures (9.2 s, 101 s, 167 s at 24 samples): within the machine's drift, not explained.
5. Eight species (not nine) are loaded; the older "nine" counts spawn areas.
6. Disk space: to really free the 1.4 GB in `D:\wl_archive`, copy it to another drive first (the pine scan must survive somewhere); section 4 of the size report says what may be deleted.

## 4. Next recommended task

Have a person play the Extra Low and Low presets for ten minutes with the real keyboard and mouse (M, T, N, X, R, a photograph at each size, all three weathers), and judge whether the daylight is pleasant. In parallel, run the MSVC build and `tools\run_daylight_regression.ps1` on it. After that: halve the opaque pass at Low (terrain material at distance, grass vertex work), then the red deer hero asset.

## 5. Where things are

| What | Where |
|---|---|
| Daylight design and verification | `daylight_only_report.md` |
| Build, run and test instructions | `final_build_report.md` |
| Regression results, photography, pixel comparisons | `final_regression_report.md` |
| Sizes, archive, disk accounting | `project_size_reduction_report.md`, `project_size_inventory.md`, `project_size_before.csv` |
| Every original file's fate | `cleanup_manifest.csv` |
| Chronology | `daylight_slimming_worklog.md` |
| Evidence map | `evidence/EVIDENCE_INDEX.md` |
| Specifications updated | `WILDLENS_CLAUDE_SPEC\GRAPHICS_AND_ENVIRONMENTS.md` (section 13), `ENGINE_ARCHITECTURE.md` (section 14), `IMPLEMENTATION_AND_VERIFICATION.md` (section 11) |
| Pre-change source backup | `backup_pre_daylight\` |
| Tools added | `tools\size_audit.ps1`, `slim_project.ps1`, `slim_new_evidence.ps1`, `archive_source.ps1`, `run_daylight_regression.ps1`, `run_perf_compare.ps1`, `compare_images.ps1` |


---

<!-- IV verbatim: final_build_report.md -->

# Final build report: fixed daylight, slimmed project (2026-11-15)

**Build result: SUCCESS (GCC, not MSVC).** A clean configure and a complete build of the slimmed project, then 1,981 unit checks with 0 failures.

## 1. What was built, and how

| Item | Value |
|---|---|
| Toolchain | portable GCC 16.2.0 (w64devkit 2.11.0, MinGW-w64), CMake and Ninja from PyPI, all in `D:\wl_toolchain` (outside the project; no MSVC, no installer, no admin rights) |
| Command | `powershell -File tools\build_mingw.ps1 -BuildDir D:\wl_build\slim` |
| Configure | clean (the directory did not exist), Ninja, Release, static runtime |
| Build | 102 of 102 steps, **198 s**, exit code 0, run from the project **after** the clean-up (no archived third-party documentation, no relocated source scan) |
| Warnings | two, both already present before this task: `WIN32_LEAN_AND_MEAN` redefined (`main.cpp`) and `_CRT_SECURE_NO_WARNINGS` redefined (`cook_main.cpp`); none in files changed here |
| Unit tests | `wl_tests.exe`: **1,981 checks, 0 failures** (1,934 before, +47 for the fixed daylight and weather presets) |
| Output | `D:\wl_build\slim\{wildlens,wl_tests,wl_cook}.exe`, copied to **`build_daylight_slim_gcc\`** with `SHA256.txt` |

| File | Size | SHA-256 |
|---|---:|---|
| `build_daylight_slim_gcc\wildlens.exe` | 5.8 MB | `087E3FEF9276AC913B55763C2F98DF2D277FEE0A84DB26F8D5EBFE27FBFF0340` |
| `build_daylight_slim_gcc\wl_cook.exe` | 3.6 MB | `C77F4CD4CF35FE4DABA4C7EF866D506B7BC87586079196C0F72F9B98AEFD760B` |
| `build_daylight_slim_gcc\wl_tests.exe` | 2.7 MB | `2C3A9696D7B3B1E1D39FA9976AB1717B6DF730DEE21A15462931F9435988FCD2` |

An earlier build of the same sources before the clean-up (`D:\wl_build\daylight`, `wildlens.exe` SHA-256 `5FD53A6D761ED692...`, same code except the menu weather notes were then two lines long) passed the first full regression: `evidence/daylight_slimming/regression_pre_cleanup/` (28 of 28). The shipped build passed the final one: `final_regression_report.md`.

**Not verified:** the MSVC build (`cmake --preset vs2022`) has never been run for this source on this PC (no Visual Studio, MSVC or Windows SDK); a GCC success says nothing about it. No second GPU was available. Nobody has played the game with a real keyboard and mouse.

## 2. Directories

| Directory | Role | Touched? |
|---|---|---|
| `build_daylight_slim_gcc\` | **current executables** (new) | created |
| `build_sprint3_gcc\`, `build_sprint2_gcc\` | the two previous verified GCC builds, kept for rollback | not modified |
| `build\` | the original MSVC tree: `Release\` (the original shipped build) and `RelWithDebInfo\wildlens.exe` are kept; compiler intermediates were removed (regenerated by `cmake --preset vs2022` on a machine with MSVC); MSVC project files and `CMakeCache.txt` kept | intermediates removed |
| `build_tools\` | MSVC cooker tree | not modified |
| `D:\wl_build\{daylight,slim}` | scratch build trees outside the project | not part of the project |

## 3. Source changed for the fixed daylight

New: `src/world/environment.cpp`. Modified: `src/world/world.hpp`, `world.cpp`, `src/game/game.cpp`, `hud.cpp`, `src/photo/capture.hpp`, `capture.cpp`, `src/render/renderer.cpp`, `sky.cpp` (comment), `src/audio/audio.cpp` (one log line), `src/main.cpp` (evidence names, new `daylight` scenario, metadata check, report text), `shaders/sky.frag`, `shaders/common.glsl` (comment), `tests/tests.cpp` (+47 checks), `CMakeLists.txt` (one source added to `wl_logic`), `tools/cook/cook_main.cpp` (archive lookup). New tools: `tools/size_audit.ps1`, `slim_project.ps1`, `archive_source.ps1`, `run_daylight_regression.ps1`, `run_perf_compare.ps1`. The pre-change copy of everything above is `backup_pre_daylight\`. Details: `daylight_only_report.md`.

## 4. Third-party trimming, proven by the build

`third_party` lost only documentation, examples, tests and CI files of five vendored libraries (1,718 files, 30.6 MB, archived with hashes to `D:\wl_archive\third_party_removed\`): `glm\doc, test`; `miniaudio\data, examples, extras, tests, website`; `imgui\examples, docs, misc`; `meshoptimizer\demo, js, gltf, tools, extern`; `glfw\docs, examples, tests`. Every header, implementation file, licence text and CMake file stays (`glm\glm`, `miniaudio.h`, `imgui` sources and backends, `glfw\src`, `glfw\deps`, `meshoptimizer\src`, `stb`, `cgltf`, `glad`). The clean build above is the proof: it configured and built from the trimmed tree without a single missing file.

## 5. How to build, run, test, recook

All commands run from the project root `D:\WILDLENS_OPTIMAL_CLAUDE_SPEC`.

```
# build (any new folder; needs D:\wl_toolchain)
powershell -File tools\build_mingw.ps1 -BuildDir D:\wl_build\mybuild
D:\wl_build\mybuild\wl_tests.exe                      # expect: 1981 checks, 0 failures

# play (interactive window)
build_daylight_slim_gcc\wildlens.exe                   # add --extra-low (integrated GPUs), --quality 0|1|2, --photo-res 0|1|2, --res W H

# scripted, input-isolated scenarios (never run the game without --auto in an unattended session)
powershell -File tools\run_overnight_scenario.ps1 -Scenario daylight -Out evidence\mytest\daylight
powershell -File tools\run_daylight_regression.ps1 [-IncludePhotoTest] [-CheckArchive]     # 32 to 42 minutes with the photography test (the two full runs took 42.1 and 32.4)

# source scans, cooker
powershell -File tools\archive_source.ps1 -Verify      # the relocated pine scan against its SHA-256
build_daylight_slim_gcc\wl_cook.exe assets_src D:\somewhere\out trees    # cooks into a scratch folder; reads the scan from the archive
```

The game rewrites `wildlens.log` in the project root on every run. The owner's original is kept in `backup_pre_sprint2\wildlens.log`; the scenario scripts restore it. A recook is deterministic, but it does **not** reproduce the shipped `assets\` byte for byte (meshes and needle atlases differ, bark textures are identical), so recook into a scratch folder and compare before replacing anything under `assets\`.

Keys are unchanged; see `daylight_only_report.md` section 6.


---

<!-- IV verbatim: final_regression_report.md -->

# Final regression report (2026-11-15)

Two complete runs of `tools/run_daylight_regression.ps1` (28 checks each, with the three-size photography test): one on the daylight build **before** the clean-up, one on the shipped build **after** it. Both are on the portable GCC build, on an Intel UHD (driver 30.0.101.3111). Every scenario is scripted (`--auto`): fixed 1/30 s steps, input isolated from the physical keyboard and mouse. No human played the game.

| Run | Project state | Executable (SHA-256) | Result | Time | Evidence |
|---|---|---|---|---:|---|
| 1 | before clean-up | `D:\wl_build\daylight\wildlens_reg1.exe` (`5FD53A6D761ED692...`) | **28 of 28 PASS** | 42.1 min | `evidence/daylight_slimming/regression_pre_cleanup/` |
| 2 | after clean-up, shipped build | `build_daylight_slim_gcc\wildlens.exe` (`087E3FEF9276AC91...`) | **28 of 28 PASS** | 32.4 min | `evidence/daylight_slimming/regression_final/` |

Run 2 also verified the relocated pine source scan (check 27) and used `-CheckArchive`. Baseline for comparison: the previous final regression, 16 of 16 (`evidence/overnight/final/regression/summary.txt`), which had no daylight, preset, species, audio, photography-metadata or archive checks; every one of its 16 checks is repeated here with the same pass rule.

## 1. The 28 checks (both runs identical in outcome)

| # | Check | Result (run 2) |
|---:|---|---|
| 1 | Unit tests | 1,981 checks, 0 failures |
| 2 | **Fixed daylight**: sun identical at every start, in every weather, after 3 simulated hours; daylight elevation; weather still varies; 6 screenshots | `DAYLIGHT VERDICT PASS`: elevation 30.21 to 30.21 degrees, max direction change 0.0, max illuminance change 0.0 |
| 3 | Behaviour scenario three times, identical state logs | `5FDB402B3C7C26A3` x3 (the same hash as the Sprint 3 final run) |
| 4 | Traversal: 6 objectives reached | 6 legs |
| 5 | Edges: player stops on the line | 4 of 4 |
| 6 | Every logged step inside the 2 km x 2 km reserve (player and all animals) | 12 steps, 0 outside |
| 7 | No vegetation outside the reserve | 60,447 instances, 0 outside |
| 8 | Tracking marker follows a fleeing animal | PASS |
| 9 | Navigation UI (T, N, X, M, clicks, resize) | 18 passed, 0 failed |
| 10 | Minimap, compass marker and full map screenshots | 5 screenshots |
| 11 | Species test twice, identical (deer, hare, fox) | 9 runs, `3D3BC4ED83770207` (same as before) |
| 12 | Deer, hare, fox: no floating, burying, leaving the reserve, obstacle overlap | 0 violations in 9 runs |
| 13 | Birds twice, identical | 9 runs, `789AEA60830F5131` |
| 14 | Birds: no floating, burying, leaving the reserve, deep wading, duck on land, obstacle overlap | 0 of 9 runs |
| 15 | Mallard flock flushes together | 6 of 6 within 0.5 s |
| 16 | UI flow: menu, field, pause, journal, summary, resize, restart, exit | exit 0 |
| 17 | Evidence shots incl. viewfinder, photographs, review, in all three weathers | exit 0 |
| 18 | All eight species load | RedDeerStag, RedDeerHind, RedDeerCalf, Fox, MountainHare, Heron, Mallard, Ptarmigan |
| 19 | Audio device starts | "Audio: playback device started (44100 Hz, 2 channels)" |
| 20 | No crash entries | 0 |
| 21 | Graphics presets Extra Low, Low, Medium, High each render both views | 8 screenshots |
| 22 | Photographs decode at their dimensions with metadata and content | 4 photographs |
| 23 | Native sizes 1800 x 1200, 3000 x 2000, 3840 x 2560 | all present |
| 24 | Metadata states the fixed daylight and no game clock | `Wildlens:Lighting = Fixed daylight, sun 30 deg above the horizon, azimuth 180 deg`; no `Wildlens:GameTime` |
| 25 | Photograph cancel works, a second begin is refused | PASS |
| 26 | Tiled render equals a single render (no seam) | 9 tiles: mean absolute difference 1.479 of 255, seam zone 1.713 |
| 27 | Relocated pine scan: archive SHA-256 equals the recorded value | `9955AC7E2F8FE28D...`, 948,849,556 bytes |
| 28 | Owner's `wildlens.log` restored and unchanged | `A10487A74223152C...` |

A note on the brief's "nine species": the build loads **eight** species definitions (red deer stag, hind and calf, fox, mountain hare, grey heron, mallard, ptarmigan). The older reports' "nine" counts animal spawn areas. All eight load and behave; nothing was removed.

## 2. Photography at the three native sizes (check 22-26, Low preset, 24 samples, 1280 x 720 window)

| Size | Tiles | Capture time run 1 | run 2 | PNG | Earlier measurement (overnight) |
|---|---:|---:|---:|---:|---|
| 1800 x 1200 | 1 | 8.7 s | 9.2 s | 4.7 MB | 7.5 to 9 s |
| 3000 x 2000 | 16 | 103.9 s | 101.2 s | 12.5 MB | 94 to 96 s |
| 3840 x 2560 ("4K long edge") | 25 | 171.9 s | 166.6 s | 20.0 MB | 145 to 149 s |

The two 3000 x 2000 and 3840 x 2560 times are 5 to 15 percent above the earlier measurements; this machine's GPU timing is documented to swing about 30 percent between sessions, so it is not evidence of a slowdown from the daylight change, and it is not explained either. No capture was downscaled: every file decodes at exactly the stated size, 24 tEXt metadata chunks each.

## 3. Did the clean-up change what the game draws?

Pixel comparison of decoded images (`tools/compare_images.ps1`, results in `evidence/daylight_slimming/relocation_test/pixel_compare_*.csv`):

| Comparison | Result |
|---|---|
| Three photographs (1800 x 1200, 3000 x 2000, 3840 x 2560) before vs after the clean-up | **pixel-identical** (0 differing bytes) |
| Fourth photograph (3000 x 2000, a second capture) | 3 bytes of 18 million differ, by at most 2 of 255 |
| Evidence screenshots 01 to 04, 05 viewfinder, 06 review before vs after | **pixel-identical** |
| Screenshots 05b (600 mm), 07 heron, 08 loch, 09 misty, 10 overcast, and the photograph taken in the 05b scene (`photos/WILDLENS_0002`), before vs after | differ (mean absolute difference 1.4 to 23 of 255); the other evidence photograph differs in 1 byte by 1 level |
| **The same shipped build run twice** (run 2 vs a repeat) | the **same five screenshots differ**, by similar amounts (05b: identical difference count) |

The last two rows are the point: those five frames contain water, rain or animation that depends on wall-clock time, so two runs of one executable already differ. The clean-up changed nothing beyond that run-to-run variation. A photograph, whose content is rendered from simulation time, comes out bit-identical.

## 4. What this regression does not prove

* It is a GCC build; the MSVC build was not run.
* No human play-through, no real keyboard or mouse (the scripts ignore both by design), one GPU (Intel UHD).
* Audio is checked only by the device starting; nobody listened.
* Sizes: the performance comparison and the size report have their own files (`evidence/daylight_slimming/performance/`, `project_size_reduction_report.md`).


---

<!-- IV verbatim: daylight_only_report.md -->

# Daylight-only environment (2026-11-15)

Status: **IMPLEMENTED AND VERIFIED** on the GCC build (not MSVC, not a human play-test). Evidence: `evidence/daylight_slimming/`.

## 1. What the project actually had (the brief's premise, checked)

The brief says the game has "afternoon" and "night" modes with selection controls. The code did not. What existed:

| Item | Where | Behaviour before |
|---|---|---|
| Three combined presets | `Environment::setWeatherPreset` in `src/world/world.cpp` | `0` "Golden evening" (solar time 16:33, sun about 10 degrees high, low and warm), `1` "Misty dawn" (06:45), `2` "Overcast showers" (14:00). Each preset set the hour **and** the weather together. |
| A running clock | `Environment::update`, `hour`, `timeScale` | The hour advanced about 3 in-game seconds per real second, so the sun moved during an expedition; a clamp in `game.cpp` stopped preset 0 at 21:00 (4.4 in-game hours, about 90 real minutes, after the start: dusk). |
| Menu selector | `drawMenu`, `hud.cpp` | Radio buttons "Golden evening / Misty dawn / Overcast showers" with notes about "low sun", "long shadows". |
| Clock on the compass | `hud.cpp` | `HH:MM` at the top right. |
| "Taken at hh:mm" in photograph review | `hud.cpp` | One line per photograph. |
| `Wildlens:GameTime` PNG metadata, `Photo::gameHour` | `capture.cpp/.hpp` | The simulated time of day. |
| `sunUp` flag, twilight handling of the sun colour | `world.cpp`, `renderer.cpp`, `sky.frag` | Night/twilight support in the sun model. |

There was **no key** that changed the time (`Action` has no such entry), no night preset and no night-only asset. So "remove the afternoon/night switching" meant: take the sun off the clock, separate weather from time, remove the clock UI and metadata, and pick one daytime.

## 2. The fixed daylight

`Environment` (`src/world/world.hpp`, `src/world/environment.cpp`) now holds constants: **solar time 12:00, day of year 270 (27 September, the start of the rut), latitude 57.27 N**. The sun is computed once in the constructor with the same solar-position and atmospheric-transmittance code as before:

| Quantity | Value |
|---|---|
| Sun elevation | **30.21 degrees** (the highest the sun gets in the glen that week) |
| Sun azimuth | **179.88 degrees** (almost due south; the glen runs east-west) |
| Direct sun illuminance at ground (R, G, B) | 120,315 / 100,761 / 76,406 lux (clear-sky transmittance; clouds are applied in the shaders as before) |
| Cloud shadow, hill shadow, cascaded shadows, sky LUT, environment cube, tone mapping, exposure | unchanged code; they simply see one constant sun |

The old golden evening put the sun about 10 degrees above the horizon. 30 degrees gives clear shadows that still model the animals, no long shadow-casting from hills across the glen floor, and a blue sky. I chose noon (not a morning or afternoon hour) because the brief asks for balanced daylight that never reads as afternoon, sunrise or sunset; a different hour is a one-constant change (`Environment::kSolarHour`).

Side effects of the constant sun: the sun and its 40-step atmosphere integral are no longer recomputed every frame; the hill-shadow map is marched once; the shadow-caster cull tube along the sun direction shrinks from about 190 m to 80 m (`renderer.cpp`).

## 3. Weather is separate and unchanged

`setWeatherPreset` now sets **only** cloud cover, fog, wind, rain and wetness. The numbers are exactly the former ones:

| Preset | Name now | Cloud | Fog density | Rain | Wind | Wetness | Former name |
|---|---|---|---|---|---|---|---|
| 0 | **Clear** | 0.32 | 0.00016 | 0 | 0.35 | 0 | Golden evening |
| 1 | **Misty** | 0.20 | 0.0065 | 0 | 0.12 | 0.5 | Misty dawn |
| 2 | **Overcast showers** | 0.92 | 0.0011 | 0.8 | 0.70 | 1.0 | Overcast showers |

Menu heading "Expedition" became "Weather"; the three notes describe weather only and fit on one line each. Names and notes live in `Environment::weatherName/weatherNote`, so the menu, the photographs and the tests agree.

## 4. What was removed, and what was kept

Removed (dead state, UI, metadata): `Environment::hour`, `timeScale`, `sunUp`, the 21:00 clamp, the twilight sun-colour path, the compass clock, the journal "Taken at" line, `Photo::gameHour`, `Wildlens:GameTime`, the `sky.frag` factor `uMisc.z` (always 1; the uniform slot is now unused), and the old preset names.

Kept on purpose (shared, not time-specific): the atmosphere and sky-view shaders, the cloud and cloud-shadow code, hill and cascaded shadows, the tone mapper, the environment cube, rain and fog, the species note "often active around dusk and dawn" (a fact about foxes, not a game state). Two shader branches for a sun below the horizon (`cloudShadow` early-out, `skyview.frag` `sunUp` ramp) are unreachable now; they are inside shared functions, evaluate to constants at 30 degrees, and removing them gains nothing measurable, so they stay.

**Resources used only by afternoon or night: none.** No texture, shader, model or audio file was exclusive to a time of day, so nothing under `assets/` or `shaders/` was deleted for this task.

## 5. Photography

* `CaptureInput.weather` carries the preset name; PNG metadata gains **`Wildlens:Lighting` = "Fixed daylight, sun 30 deg above the horizon, azimuth 180 deg"** and loses `Wildlens:GameTime`. `Wildlens:Weather` now reads Clear / Misty / Overcast showers.
* The sun cannot change between the tiles of one photograph or between photographs: it is constant for the life of the process. The photography test now also requires the lighting field and the absence of the old field.
* Metering is real physics, not a fudge: the same scene in the new light is metered at 1/800 s (f/5.6, ISO 400) where the golden evening needed 1/160 s, and the "slow shutter for this lens: crouch to brace" warning no longer appears in that shot.

## 6. Final key bindings (unchanged; none controlled time)

W A S D move, Left Shift sprint, Left Ctrl or C crouch, right mouse raise the camera, F half-press focus, left mouse shutter, L next lens, E / Q zoom in / out, Up / Down shutter speed, Left / Right aperture, Page Up / Page Down ISO, = / - exposure compensation, [ / ] white balance, X exposure mode, V AF mode, B AF point, comma / period manual focus, Z clip warning, Tab photographs, J journal, Esc pause, F3 debug, F10 end expedition, M full map, T track next target, N minimap orientation, R photograph size.

## 7. Verification

| Check | Result |
|---|---|
| Unit tests | **1,981 checks, 0 failures** (1,934 before; 47 new for the environment: unit-length daylight sun, 20-60 degree elevation, southern sky, strong lux, sun unchanged after 3 hours of updates and after every weather preset, out-of-range preset = clear, the three weathers differ, names carry no time-of-day word) |
| `--auto daylight` | `DAYLIGHT VERDICT PASS`: elevation 30.21 to 30.21, maximum direction change 0.0, maximum illuminance change 0.0 over 8 checks (three weathers at start and after 5.5 s, start and end of a 3 simulated-hour run); clear, misty and overcast differ in cloud, fog and rain |
| Regression (`tools/run_daylight_regression.ps1`) | see `final_regression_report.md` |

Screenshots (before = shipped Sprint 3 build, after = daylight build, same scripted viewpoints, 1600 x 900, High):

| View | Before | After |
|---|---|---|
| Menu | `screens_before/flow/flow_menu.png` | `screens_after/flow/flow_menu.png` |
| Landscape (establishing) | `screens_before/evidence/01_establishing.png` | `screens_after/evidence/01_establishing.png` |
| Loch vista | `screens_before/evidence/08_loch_reflection.png` | `screens_after/evidence/08_loch_reflection.png` |
| Wildlife (stag and herd) | `.../02_animal_midrange.png`, `03_animal_closeup.png`, `04_hind_and_herd.png` | same names under `screens_after/evidence/` |
| Viewfinder | `screens_before/evidence/05_viewfinder.png`, `05b_viewfinder_600mm.png` | same names under `screens_after/evidence/` |
| Photograph review | `06_photo_review.png` | same |
| Weather in daylight | (golden evening only) | `screens_after/evidence/09_misty.png`, `10_overcast_rain.png`; `daylight_test/run1/d0..d2_*_vista.png`, `*_stag.png` |

Honest notes: the look changed from warm, low, long-shadowed evening to neutral high daylight on purpose; the grass reads paler and the sunlit slopes are brighter. The brief's "no visual regression in the daylight environment" can only be judged against the two weather states that were already daytime (overcast showers at 14:00 before with the sun about 26 degrees high, 30 degrees now); its geometry, materials and post-processing are unchanged, and only the sun elevation differs. No person has looked at it live.


---

<!-- IV verbatim: project_size_reduction_report.md -->

# Project size reduction report (2026-11-15)

Everything here is measured, not estimated: `tools/size_audit.ps1` hashed and sized every file before the work (`evidence/daylight_slimming/inventory_before/`) and again at the end (`inventory_after/`); every change is in `cleanup_manifest.csv` (one row per original file) and `evidence/daylight_slimming/cleanup_log.csv`. "MiB" = 1,048,576 bytes (what Windows Explorer calls MB or GB). Methodology and the classification of every folder: `project_size_inventory.md`.

## 1. Result

| | Before | After | Change |
|---|---:|---:|---:|
| **Project folder, logical size** | **2,966,039,754 bytes = 2,828.6 MiB** | **1,785,813,621 bytes = 1,703.1 MiB** | **-1,180,226,133 bytes = -1,125.6 MiB = -39.8 %** |
| Size on disk (4 KB clusters) | 2,976,165,888 bytes | 1,791,623,168 bytes | -1,184,542,720 bytes |
| Files | 4,204 | 2,427 | -1,777 |
| Folders | 732 | 641 | -91 |

Of the 4,204 original files: **2,064 preserved** in place (2,042 byte-identical to the audit, 21 edited on purpose with a backup in `backup_pre_daylight\`, the owner's `wildlens.log` checked separately), **358 removed**, **1,781 archived** (moved out of the project to `D:\wl_archive`), **1 relocated** (the pine source scan, which the cooker still reads from there). 364 files were added: the new build, backup, tools, reports and this task's evidence (274.9 MiB, section 5).

## 2. By folder and category (disjoint rows; they add up to the totals)

| Folder / category | Before MiB | After MiB | Saved MiB | What happened |
|---|---:|---:|---:|---|
| Evidence (`evidence/`) | 1,077.3 | 990.4 | 86.9 | originals: 123.2 duplicates removed + 223.7 diagnostic frames archived (346.9 out); this task's own evidence: +260.1 (after removing 105 duplicates, 176.9, and archiving 226.8 more) |
| Build intermediates (`build/`) | 121.5 | 17.2 | 104.3 | 292 MSVC intermediates removed (80.5), 9 RelWithDebInfo libraries/symbols archived (23.9); `build\Release\` and `RelWithDebInfo\wildlens.exe` kept |
| Duplicate files (removed) | | | 136.9 | **a subset of the evidence and backup rows, not an extra row**: 66 byte-identical files, 59 in `evidence/` (123.2) and 7 in `backup_pre_sprint2\build_Release\` (13.7) |
| Backups | 15.1 | 2.2 | 12.9 | the redundant `backup_pre_sprint2\build_Release\` copy of the original MSVC build removed (13.7); new `backup_pre_daylight\` (+0.8) is the recovery copy of the pre-change source |
| Source asset archive (`assets_src/`) | 1,263.4 | 358.5 | 904.9 | `pine_tree_01.bin` relocated to `D:\wl_archive\WILDLENS_assets_src\`; everything else the cooker needs stays |
| Runtime assets (`assets/` 186.9, `cache/` 64.0) | 250.9 | 250.9 | 0.0 | untouched: no texture, model, shader or sound changed |
| Third-party libraries (`third_party/`) | 47.6 | 17.0 | 30.6 | 1,718 documentation, example and test files archived; headers, sources, licences, CMake files stay |
| Builds kept (`build_sprint2_gcc`, `build_sprint3_gcc`, `build_tools`, new `build_daylight_slim_gcc`) | 29.0 | 41.2 | -12.2 | the new shipped build is added; the earlier ones are kept for rollback |
| User-owned data (`photos/`, `wildlens.log`) | 22.9 | 22.9 | 0.0 | untouched, hashes re-checked |
| Source code, shaders, tests, tools, specifications, reports | 1.0 | 1.0 | 0.0 | edited and extended (about +0.1); the new reports and `cleanup_manifest.csv` (1.8) are in the next row |
| New documents and manifests in the root | 0.0 | 1.9 | -1.9 | reports, `cleanup_manifest.csv` (1.8 MiB), `project_size_before.csv` |
| **Entire project** | **2,828.6** | **1,703.1** | **1,125.6** | |

Excluding this task's own new evidence (260.1 MiB), the new build (12.2), the new backup (0.8) and the new documents (1.9), the same files that were there before occupy about 1,428 MiB, which is 49.5 % less than the original.

## 3. Folder size versus disk space (the distinction the brief asked for)

* **Project folder size** fell by **1,125.6 MiB (39.8 %)**.
* **Disk space actually freed** is only what was deleted outright: **358 files, 217.4 MiB** (66 byte-identical duplicates 136.9 MiB, 292 regenerable compiler files 80.5 MiB).
* **Moved, not freed:** 1,782 original files, **1,183.1 MiB**, are now in `D:\wl_archive` (1,781 archived, 1 relocated). `D:` is the same physical drive as the project; there was no external drive (`C:` has 3 GB free). So this part reduces the project folder but frees no disk space. To free it, copy `D:\wl_archive` to another drive and then delete it here (section 4 says what must stay).
* This task also **created** 274.9 MiB inside the project and 226.8 MiB in the archive (evidence, a backup, a build), so the combined space used on `D:` by the project and the archive went **up by about 285 MiB** (3,113.7 MiB now against 2,828.6 MiB before). Deleting `D:\wl_archive\evidence_daylight_*` (226.8 MiB, screenshots of the verification runs) would bring that to +58 MiB.

## 4. Archive: exact locations and what can go

`D:\wl_archive\` (outside the project; manifest `D:\wl_archive\ARCHIVE_MANIFEST.csv`, copy `evidence/daylight_slimming/archive_manifest_copy.csv`): 1,854 files, 1,409.9 MiB. **All 1,854 were re-hashed at their archive location after copying and equal the audited SHA-256** (0 problems).

| Archive folder | Files | MiB | What it is | May be deleted? |
|---|---:|---:|---|---|
| `WILDLENS_assets_src\trees\pine_tree_01\` | 1 | 904.9 | the 905 MB tree scan (SHA-256 `9955AC7E2F8FE28D...`, 948,849,556 bytes) | **No**: needed to recook the pine trees. Keep it, or copy it to another drive and put the new folder in `assets_src\EXTERNAL_SOURCES.txt`. `tools\archive_source.ps1 -Restore` brings it back into the project. |
| `evidence_sprint2_s2-01_diag\` | 54 | 223.7 | experiment frames of the Sprint 2 driver diagnosis | yes, if the logs and the two kept frames are enough |
| `third_party_removed\` | 1,718 | 30.6 | docs, examples, tests of five libraries (no licence text: those stay in the project) | yes: upstream releases carry them |
| `build_RelWithDebInfo\` | 9 | 23.9 | MSVC libraries and symbols | only if MSVC symbols are not needed |
| `evidence_daylight_*` | 72 | 226.8 | screenshots of this task's verification runs | yes |

## 5. This task's own evidence

The regressions, before/after pictures and tests produced 663 MiB of evidence, mostly PNG. 105 byte-identical duplicates (176.9 MiB) were removed and 72 files (226.8 MiB) archived, leaving 260.1 MiB in the project (the before/after pictures 101 MiB, the final regression 141 MiB including the three native-size photographs, the rest logs and tables). It is mapped in `evidence/EVIDENCE_INDEX.md`.

## 6. How each removal was made safe, and the verification results

1. Every file's SHA-256 was taken in the audit before anything changed. At removal time the script re-hashed the file again and **refused** if it differed (0 refusals).
2. **Duplicates** (66 originals and 105 task-created): the canonical copy had to exist and be re-hashed equal first; the owner's `photos\` and `build\Release\` always win; otherwise `sprint2\final` > `sprint2` > `audit_s1` > `overnight\final\regression` > `overnight` (lowest path breaks ties). All 171 pairs are in `evidence/daylight_slimming/removed_duplicates_index.csv` (`RemovedPath`, `CanonicalPath`, `Sha256`, `Bytes`), and all 66 canonical copies of the originals were re-checked after the removal.
3. **Archived and relocated files**: the archive copy was re-hashed before the original was deleted; the final re-check of all 1,854 passed.
4. **Compiler intermediates** (292 files in `build\wildlens.dir`, `imgui.dir`, `glad.dir`, `wl_cook.dir`, `wl_logic.dir`, `wl_tests.dir`, `third_party\` with extensions `.obj .ilk .pdb .tlog .pch .idb .exp .recipe .lastbuildstate .lib`): regenerable by `cmake --build` on a machine with MSVC; the CMake and Visual Studio project files stay. The only MSVC binaries (`build\Release\`, `build\RelWithDebInfo\wildlens.exe`) stay because they cannot be rebuilt on this PC.
5. **Third-party trimming** was proven by a clean configure and full build of the slimmed project (102 of 102 steps, 198 s) and 1,981 passing unit checks.
6. **The pine scan** was proven by recooking the three trees (36 files) from the original location, through a scratch source tree that lacked the `.bin`, and from the real slimmed project: all three outputs are byte-identical (`evidence/daylight_slimming/relocation_test/recook_verification.csv`), and a missing archive stops the cooker with a message.
7. **Nothing was done to**: `assets/` (136 files), `cache/`, `photos/`, `wildlens.log`, `sprint1.md`, `sprint2.md`, any licence file, any source file except the deliberate edits. All unchanged by hash.
8. Exact paths of every removed, archived and relocated file, with size, SHA-256, reason, dependency check, backup location and verification result: **`cleanup_manifest.csv`** (4,204 rows, columns Original path, Action, Original size (bytes), SHA-256, Reason, Dependency check, Backup location, Verification result). Counts: KEPT 2,064, REMOVED 358, ARCHIVED 1,781, RELOCATED 1.

Per-stage totals (also in `cleanup_plan.csv`):

| Stage | Action | Files | MiB |
|---|---|---:|---:|
| `dups` | REMOVED | 66 | 136.9 |
| `diag` | ARCHIVED | 54 | 223.7 |
| `build` | REMOVED / ARCHIVED | 292 / 9 | 80.5 / 23.9 |
| `thirdparty` | ARCHIVED | 1,718 | 30.6 |
| `pine` | RELOCATED | 1 | 904.9 |

## 7. What is still large (top of `inventory_after/largest100_after.csv`)

| MiB | Path | Kept because |
|---:|---|---|
| 141.1 | `assets_src\realworld\s2_20240918_TCI.tif` | Sentinel-2 image, cooker input for the terrain colour |
| 64.0 | `cache\terrain.bin` | terrain cache; regenerable but kept so start-up time does not change (an option worth up to 64 MiB) |
| 27.6, 22.0 | `assets_src\realworld\dem_N57_00_W005.tif`, `..._W006.tif` | elevation data, cooker input |
| 22.3 / 22.3 / 22.0 | `evidence\overnight\photo_capture\run1,run2\...\WILDLENS_0003_RedDeerStag.png`, `...\compare\WILDLENS_0921...` | the Sprint 3 high-resolution test photographs (unique, not byte-identical to each other) |
| 20.7, 16.9 | `assets_src\trees\fir_sapling\fir_sapling.bin`, `pine_sapling_small.bin` | the two smaller tree scans, still needed by the cooker and small enough to keep in place |
| 20.0 | `evidence\daylight_slimming\regression_final\phototest\photos\WILDLENS_0003_RedDeerStag.png` | the 3840 x 2560 photograph of the final regression |

`assets/` (186.9 MiB cooked textures, models and terrain data) was **not touched** and is the runtime quality: no texture was downsampled, no model simplified, nothing recompressed.

## 8. Options not taken (all would change the look or the start-up, or need a decision)

* `cache/terrain.bin` (64 MiB) could be deleted and regenerated at the first start; start-up time would change and this was not measured, so it was kept.
* `assets/tex/*_n.wlt` down-steps were proposed in the Sprint 3 plan; the brief forbids any quality reduction, so they were not done.
* A lean runtime package (executables, `assets/`, `cache/`, shaders) was not built: the red deer models are `demo-only` in the manifest, so a package that contains them would be a redistribution that was not cleared.

*Note on timing:* the "after" audit was taken before `final_checkpoint.md` and the last edits to the worklog and reports were written (together under 0.1 MiB), so the folder is a few tens of kilobytes larger than the totals above.


---

<!-- IV verbatim: overnight_checkpoint.md -->

> **Superseded on 2026-11-15 (daylight-only and slimming task).** The authoritative current state is now `final_checkpoint.md`; this file describes the state before that task. The game no longer has presets that bundle time and weather (Clear, Misty, Overcast showers, always in one fixed daylight); the pine source scan is no longer inside `assets_src/` (see `assets_src/EXTERNAL_SOURCES.txt`); `build_daylight_slim_gcc\` holds the current executables; `tools\run_daylight_regression.ps1` is the current regression.

# Overnight checkpoint (authoritative recovery document)

Last updated: 2026-11-15 ~11:10 (machine clock). Status: **all phases P0-P7 worked through; final regression 16/16 PASS; nothing is running.**

## State
- P0 baseline: DONE (11/11 PASS on the Sprint 2 build, evidence\overnight\build\baseline).
- P1 Sprint 2.1 verification: DONE for scripted verification (navverify 18/18, tracking, route, species, mammals, birds, flow, evidence). NOT done: any human play-through, real keyboard/mouse, MSVC.
- P2 high-resolution photography: DONE and verified twice (photo_capture\run1, run2): 1800x1200 7.5-9 s, 3000x2000 94-96 s, 3840x2560 145-149 s at 24 samples; metadata, cancel, resize during capture, seam test, review; before/after crops in photo_capture\compare.
- P3 photo-mode: audited and documented (report section 5); no anisotropy/shader change; close-up asset needs recorded; assets untouched.
- P4 heron / mallard flock / ptarmigan: DONE and verified (unit tests 1,934 checks; birds x2; screenshots birds\run4).
- P5 Intel UHD: DONE and measured: CPU/GPU overlap (frame fence) -27 %; Low-preset shading shortcuts (~5 %); Extra Low preset averages 30.9-32.7 fps at a 1080p window (0.5 internal scale); Low 22-24 fps.
- P6 specs: PHOTOGRAPHY 11-12, WILDLIFE 11, ENGINE 13, GRAPHICS 12, IMPLEMENTATION 10 written; CLAUDE, PROJECT_VISION, RESEARCH_AND_ASSETS unchanged by choice.
- P7 inventory: DONE (evidence\overnight\final\inventory, report section 8). Nothing deleted.

## Build / run
- Shipped (new folder, GCC build): build_sprint3_gcc\{wildlens,wl_tests,wl_cook}.exe + SHA256.txt (wildlens.exe E5368BEC63D87C05...). build_sprint2_gcc\ and build\ are untouched.
- Build dir D:\wl_build\sprint3 (powershell -File tools\build_mingw.ps1 -BuildDir D:\wl_build\sprint3). wl_tests: 1934 checks, 0 failures.
- Regression: powershell -File tools\run_sprint3_regression.ps1 [-IncludePhotoTest] (about 25 min without the photo test). Single scenario: tools\run_overnight_scenario.ps1 -Scenario <name> -Out <dir>. A/B perf: tools\run_perf_ab.ps1.
- Scenarios: species, birds, mammals, navverify, phototest, route, tracking, evidence, flow, behaviour, navshots, reservetour, qualitycompare, determinism, animqa.
- wildlens.log in the project root is the owner's log: restored from backup_pre_sprint2\wildlens.log after every run (verified equal at the end).

## Rules to keep
- Do not modify: assets\, cache\, build\, photos\, wildlens.log (original), sprint1.md, sprint2.md, evidence\ except evidence\overnight\. Verified unchanged at the end (photos match the pre-Sprint-2 SHA-256 manifest).
- Backup of the post-Sprint-2 source: backup_overnight_start\.

## Next actions (for the next session, in order)
1. A person plays the Extra Low and Low builds for ten minutes with the real keyboard and mouse (map, T/N/X/M/R, a photograph at each size), also on a second GPU if available; judge the one extra frame of input latency from the frame-fence change (WL_OPT_OFF=overlap restores the old behaviour).
2. MSVC build (cmake --preset vs2022) and run tools\run_sprint3_regression.ps1 on it.
3. Performance: halve the opaque pass at Low (terrain material at distance, grass vertex work and shading), half-resolution bloom, cut CPU p95 (instance gathering); re-measure High and Medium.
4. Replace the red deer with a rigged hero mesh with itemised provenance; then eye and fur shading.
5. Sprint 4 cleanup candidates are in overnight_report.md section 8 (needs the owner's go-ahead).


---

# PART V — LONG LOGS NOT REPRODUCED HERE

Chronological logs and audit tables whose conclusions are in Part I section 8 and in the reports above. Originals (SHA-256 in cleanup2_manifest.csv) are in D:\wl_archive\cleanup2\: sprint1.md (Sprint 1 audit, 128 KB: requirement traceability matrix), sprint2.md (Sprint 2 report, 35 KB: S2-01 to S2-06 detail), overnight_report.md (23 KB), overnight_worklog.md (17 KB), daylight_slimming_worklog.md (11 KB), project_size_inventory.md (10 KB), RESUME_OVERNIGHT.md (a resume prompt for a finished session).
