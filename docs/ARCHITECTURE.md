# WILDLENS — Architecture

This document describes the clean, examiner-friendly source layout of WILDLENS, how subsystems map to directories, and how CMake library boundaries isolate pure logic from OpenGL and platform code.

## Top-Level Directory Layout

```text
WILDLENS_OPTIMAL_CLAUDE_SPEC/
├── assets/                 # Runtime cooked assets (models, textures, audio, realworld, manifest.csv)
├── assets_src/             # Source assets & cooker inputs (plus EXTERNAL_SOURCES.txt archive link)
├── backup_pre_sprint2/     # Retained for regression script's owner-log restore check (wildlens.log)
├── build/                  # Existing MSVC build directory
├── build_daylight_slim_gcc/# Baseline binary required by run_safari_regression.ps1 (-Baseline)
├── build_release_gcc/      # Preserved baseline release build (wildlens.exe, wl_tests.exe, wl_cook.exe)
├── build_tools/            # Existing MSVC cooker build directory
├── build_zebra_work/       # Default work directory used by tools/zebra/common.py
├── cache/                  # Runtime generated terrain cache (terrain.bin)
├── docs/                   # Consolidated project documentation
├── evidence/               # Verification logs, CSVs, and regression evidence
├── photos/                 # Captured user photographs
├── shaders/                # GLSL 4.50 shaders (terrain, mesh, fur, grass, water, sky, post)
├── src/                    # Modular C++20 source tree (74 files, 0 empty folders)
├── tests/                  # Unit-test executable (tests.cpp)
├── third_party/            # Vendored dependencies (GLFW, GLAD, GLM, ImGui, meshopt, stb, cgltf, miniaudio)
├── tools/                  # Asset cooker, audio/zebra pipelines, build/regression/packaging scripts
├── CMakeLists.txt          # Root CMake build configuration
├── CMakePresets.json       # CMake presets (vs2022)
├── CLAUDE.md               # Historical engineering log, specs, and evidence index
└── README.md               # Project introduction and documentation links
```

## Source Tree (`src/`)

Every top-level folder in `src/` has a clear, single-responsibility name so any subsystem can be opened immediately during a code review:

```text
src/
├── animals/                        # All 10 playable species + shared animal systems
│   ├── shared/
│   │   ├── wildlife.{hpp,cpp}      # Species, Animal, spawning, steering, state execution
│   │   ├── animation.{hpp,cpp}     # RigInfo, AnimPlayer, foot/head detection, blending
│   │   ├── behaviour.{hpp,cpp}     # ReactionStyle, BehaviourProfile, BrainState, brainStep()
│   │   └── perception.{hpp,cpp}    # Shared disturbance meter calculation
│   ├── deer/
│   │   └── red_deer.hpp            # RedDeerStag, RedDeerHind, RedDeerCalf profiles & sense radii
│   ├── elephant/
│   │   └── elephant.hpp            # African elephant profile & sense radii
│   ├── zebra/
│   │   └── zebra.hpp               # Plains zebra profile & sense radii
│   ├── birds/
│   │   └── birds.hpp               # Grey heron, mallard, ptarmigan profiles & sense radii
│   └── other_species/
│       └── fox_and_hare.hpp        # Red fox and mountain hare profiles & sense radii
│
├── assets/                         # Asset binary formats, provenance ledger, GPU cache
│   ├── format.hpp                  # GL-free .wlm/.wlt binary format (shared by cooker, tests, game)
│   ├── manifest.{hpp,cpp}          # CSV asset provenance ledger
│   └── assets.{hpp,cpp}            # GPU model/texture cache
│
├── audio/                          # Spatial audio and wildlife call scheduling
│   ├── audio.{hpp,cpp}             # miniaudio playback engine, DSP mixer, offline test mode
│   ├── calls.{hpp,cpp}             # Call clip CSV loader and proximity call scheduler
│   └── spatial.{hpp,cpp}           # Distance attenuation and stereo panning math
│
├── camera/                         # Everything related to the camera and photography pipeline
│   ├── rig/
│   │   └── camera_rig.{hpp,cpp}    # Settings ladders, exposure modes, one-shot manual focus, sway
│   ├── optics/
│   │   └── optics.{hpp,cpp}        # Thin-lens CoC, EV100, DoF, white balance, lens catalogue
│   └── photography/
│       ├── capture.{hpp,cpp}       # Tiled sub-frame accumulation job & PNG saving
│       ├── evaluate.{hpp,cpp}      # Transparent multi-row photographic evaluation
│       ├── png_meta.{hpp,cpp}      # PNG tEXt metadata read/write
│       └── stb_write_decl.cpp      # stb_image_write implementation translation unit
│
├── core/                           # Platform windowing, input mapping, logging
│   ├── bindings.{hpp,cpp}          # Live key/mouse binding table (single source of truth)
│   ├── log.hpp                     # Logging macros and file output (wildlens.log)
│   └── platform.{hpp,cpp}          # GLFW window, input polling, data-root lookup, loading screen
│
├── game/                           # Game loop, deterministic RNG, scripted verification scenarios
│   ├── game.{hpp,cpp}              # Game loop, fixed step, player update, tracking, objectives
│   ├── rng_scatter.{hpp,cpp}       # Deterministic Pcg32 RNG and scatter utilities
│   └── scenarios/
│       ├── scenarios_safari.inl    # Safari, audio, controls, nav, and movement scenarios
│       └── scenarios_focus.inl     # Manual focus (F) and photograph sharpness scenarios
│
├── player/                         # Player movement and navigation logic (no GL)
│   ├── movement/
│   │   └── gaits.hpp               # Walk/sprint/crouch/raised speeds, stride, bob, perceived speed
│   └── navigation/
│       ├── mapview.{hpp,cpp}       # World <-> screen projection, bearings, distance formatting
│       ├── nearby.{hpp,cpp}        # Species map markers and nearby-wildlife grouping
│       └── pathfind.{hpp,cpp}      # Grid A* pathfinder with string-pulling
│
├── rendering/                      # Core OpenGL 4.5 forward HDR renderer
│   ├── gl.{hpp,cpp}                # RAII GL objects, shader compiler, debug output, GPU timers
│   ├── renderer/
│   │   └── renderer.{hpp,cpp}      # Frame orchestration, shadows, reflection, animals, fur, ID mask
│   └── post_processing/
│       └── post.cpp                # TAA, DoF, bloom, composite, clip warning, exposure metering
│
├── ui/                             # Dear ImGui user interface
│   ├── hud/
│   │   └── hud.cpp                 # HUD, menu, review, journal, summary, pause, field notes
│   ├── navigation/
│   │   └── nav_ui.cpp              # Minimap, full reserve map, tracker readout, compass marker
│   └── controls/
│       ├── controls.{hpp,cpp}      # Control metadata table & field key legend (no GL)
│       └── controls_ui.cpp         # Controls/Help panel & top-right sound/help buttons
│
├── vegetation/                     # Trees, rocks, impostors, and grass rendering
│   └── vegetation.cpp              # Instancing, impostor baking, view culling, grass draw pass
│
├── world/                          # Reserve, world physics/steering, terrain, sky, and weather
│   ├── world.{hpp,cpp}             # World container, obstacle spatial hash, feeler steering, scatter
│   ├── reserve.{hpp,cpp}           # 2 km x 2 km bounds, spawn areas, points of interest
│   ├── terrain/
│   │   ├── terrain_gen.{hpp,cpp}   # Copernicus DEM loader, erosion, and cache
│   │   └── terrain_render.cpp      # Renderer::initTerrain() and drawTerrain()
│   ├── sky/
│   │   └── sky.cpp                 # Cloud noise, ray-marched hill shadows, sky LUT & env cube
│   └── weather/
│       └── environment.cpp         # Fixed-daylight sun and three weather presets
│
└── main.cpp                        # Entry point, CLI flags, crash handler, scenario driver
```

## Related Shaders & Assets (Kept at Original Runtime Paths)

To preserve runtime resolution unchanged, shaders remain in `shaders/` and assets in `assets/`:

- **Vegetation:** `src/vegetation/vegetation.cpp` + `shaders/mesh.*`, `shaders/impostor.*`, `shaders/grass.*`
- **Animals:** `src/animals/` + `shaders/mesh.*`, `shaders/fur.frag`, `shaders/id.frag` + `assets/models/*.wlm`, `assets/tex/*`
- **Water & lighting:** `src/rendering/renderer/renderer.cpp`, `src/world/sky/sky.cpp`, `shaders/water.*`, `shaders/common.glsl`, `shaders/atmosphere.glsl`
- **Camera & focus:** `src/camera/` + `shaders/dof.frag`, `shaders/accum.frag`, `shaders/meter.frag`, `shaders/composite.frag`
- **Player movement & input:** `src/player/movement/gaits.hpp`, `Game::updatePlayer` in `src/game/game.cpp`, `src/core/bindings.{hpp,cpp}`, `src/core/platform.cpp`

## CMake Target & Dependency Boundaries

`CMakeLists.txt` exposes `src/` as the include root through `wl_common`, so every `#include` names its subsystem explicitly (for example `#include "animals/shared/behaviour.hpp"`, `#include "camera/optics/optics.hpp"`).

```mermaid
flowchart LR
  wl_common["wl_common (INTERFACE: src/, glm, stb, cgltf, miniaudio)"]
  wl_logic["wl_logic (STATIC: pure logic, no GL)"]
  wl_audio["wl_audio (STATIC: miniaudio mixer)"]
  wl_cook["wl_cook (offline asset cooker)"]
  wl_tests["wl_tests (unit tests)"]
  wildlens["wildlens (game executable)"]

  wl_common --> wl_cook
  wl_common --> wl_logic
  wl_logic --> wl_audio
  wl_logic --> wl_tests
  wl_audio --> wl_tests
  wl_logic --> wildlens
  wl_audio --> wildlens
```

- **`wl_logic`** compiles with **zero OpenGL or GLFW dependencies**, allowing fast, deterministic unit testing of optics, focus, evaluation, animal perception/behaviour, navigation, controls, manifest loading, RNG, reserve rules, and PNG metadata.
- **`wl_audio`** isolates `miniaudio` playback/DSP so `wl_tests.exe` exercises the real mixer in offline mode without requiring an audio device.
- **`wl_cook`** depends only on `wl_common` and `meshoptimizer`.
- **`wildlens`** links `wl_logic`, `wl_audio`, `glad`, `glfw`, and `imgui`.

## Render Frame Pipeline

1. Update simulation (fixed step) and camera.
2. Update sky view LUT, ray-marched hill shadow, and environment cube (throttled).
3. Render cascaded shadow maps.
4. Render planar loch reflection pass.
5. Depth prepass (terrain, vegetation, animals).
6. SSAO + blur.
7. Opaque shading (depth `EQUAL`): terrain, instanced vegetation/impostors, skinned animals, fur shells, grass.
8. Sky and atmosphere.
9. Water and particles.
10. Post-processing: TAA, live viewfinder DoF, bloom, tone mapping, exposure metering, composite, and ImGui UI.
