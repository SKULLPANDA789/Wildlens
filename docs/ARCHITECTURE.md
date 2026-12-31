# WILDLENS — Architecture

This document describes the reorganised source architecture of WILDLENS, how subsystems map to directories, and how CMake library boundaries isolate pure logic from OpenGL and platform code.

## Top-Level Directory Layout

```text
WILDLENS_OPTIMAL_CLAUDE_SPEC/
├── assets/                 # Runtime cooked assets (models, textures, audio, realworld, manifest.csv)
├── assets_src/             # Source assets & cooker inputs (plus EXTERNAL_SOURCES.txt archive link)
├── cache/                  # Runtime generated terrain cache (terrain.bin)
├── docs/                   # Consolidated project documentation
├── evidence/               # Verification logs, CSVs, and regression evidence
├── photos/                 # Captured user photographs
├── shaders/                # GLSL 4.50 shaders (terrain, mesh, fur, grass, water, sky, post)
├── src/                    # Reorganised C++20 source tree (74 files)
├── tests/                  # Unit-test executable (tests.cpp)
├── third_party/            # Vendored dependencies (GLFW, GLAD, GLM, ImGui, meshopt, stb, cgltf, miniaudio)
├── tools/                  # Asset cooker, audio/zebra pipelines, build/regression/packaging scripts
├── CMakeLists.txt          # Root CMake build configuration
├── CMakePresets.json       # CMake presets (vs2022)
├── CLAUDE.md               # Full historical engineering doc, specs, and evidence index
└── README.md               # Project introduction and documentation links
```

## Source Tree (`src/`)

```text
src/
├── core/                           # Platform windowing, input mapping, logging
│   ├── bindings.{hpp,cpp}          # Live key/mouse binding table (single source of truth)
│   ├── log.hpp                     # Logging macros and file output (wildlens.log)
│   └── platform.{hpp,cpp}          # GLFW window, input polling, data-root lookup, loading screen
│
├── engine/                         # Application loop, assets, RNG, scripted scenarios
│   ├── assets/
│   │   ├── format.hpp              # GL-free .wlm/.wlt binary format (shared by cooker, tests, game)
│   │   ├── manifest.{hpp,cpp}      # CSV asset provenance ledger
│   │   └── assets.{hpp,cpp}        # GPU model/texture cache
│   ├── scenarios/
│   │   ├── scenarios_safari.inl    # Safari, audio, controls, nav, and movement scenarios
│   │   └── scenarios_focus.inl     # Manual focus (F) and photograph sharpness scenarios
│   ├── game.{hpp,cpp}              # Game loop, fixed step, player update, tracking, objectives
│   └── rng_scatter.{hpp,cpp}       # Deterministic Pcg32 RNG and scatter utilities
│
├── player/                         # Player movement and navigation logic (no GL)
│   ├── movement/
│   │   └── gaits.hpp               # Walk/sprint/crouch/raised speeds, stride, bob, perceived speed
│   └── navigation/
│       ├── mapview.{hpp,cpp}       # World <-> screen projection, bearings, distance formatting
│       ├── nearby.{hpp,cpp}        # Species map markers and nearby-wildlife grouping
│       └── pathfind.{hpp,cpp}      # Grid A* pathfinder with string-pulling
│
├── camera/                         # Camera rig, optics, and photography pipeline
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
├── wildlife/                       # Shared simulation + species-specific tuning profiles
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
├── environment/                    # World, reserve, terrain, vegetation, sky, and weather
│   ├── world.{hpp,cpp}             # World container, obstacle spatial hash, feeler steering, scatter
│   ├── reserve.{hpp,cpp}           # 2 km x 2 km bounds, spawn areas, points of interest
│   ├── terrain/
│   │   ├── terrain_gen.{hpp,cpp}   # Copernicus DEM loader, erosion, and cache
│   │   └── terrain_render.cpp      # Renderer::initTerrain() and drawTerrain()
│   ├── vegetation/
│   │   └── vegetation.cpp          # Tree/rock instancing, impostor baking, and grass rendering
│   ├── sky/
│   │   └── sky.cpp                 # Cloud noise, ray-marched hill shadows, sky LUT & env cube
│   └── weather/
│       └── environment.cpp         # Fixed-daylight sun and three weather presets
│
├── rendering/                      # Core OpenGL 4.5 forward HDR renderer
│   ├── gl.{hpp,cpp}                # RAII GL objects, shader compiler, debug output, GPU timers
│   ├── renderer/
│   │   ├── renderer.{hpp,cpp}      # Frame orchestration, shadows, reflection, animals, fur, ID mask
│   │   └── ...                     # (water rendering executes via Renderer::renderScene + shaders/water.*)
│   └── post_processing/
│       └── post.cpp                # TAA, DoF, bloom, composite, clip warning, exposure metering
│
├── audio/                          # Spatial audio and wildlife call scheduling
│   ├── audio.{hpp,cpp}             # miniaudio playback engine, DSP mixer, offline test mode
│   ├── calls.{hpp,cpp}             # Call clip CSV loader and proximity call scheduler
│   └── spatial.{hpp,cpp}           # Distance attenuation and stereo panning math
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
└── main.cpp                        # Entry point, CLI flags, crash handler, scenario driver
```

## Where Specific Features Live

Empty directories are intentionally avoided. Features implemented as shaders or inside cohesive classes live in these locations:

- **Water rendering:** `src/rendering/renderer/renderer.cpp` (reflection & water pass) and `shaders/water.{vert,frag}`
- **Lighting & shadows:** `src/rendering/renderer/renderer.cpp` (cascaded shadows, frame UBO), `src/environment/sky/sky.cpp` (hill shadow ray-march & IBL env cube), and `shaders/common.glsl`
- **Trees & grass:** `src/environment/vegetation/vegetation.cpp`, `shaders/mesh.*`, `shaders/impostor.*`, and `shaders/grass.*`
- **Focus state machine:** `src/camera/rig/camera_rig.{hpp,cpp}` (`focusOnce`, `driveFocus`, `turnFocusRing`) and depth probe in `src/rendering/renderer/renderer.cpp` (`requestDepthProbe`)
- **Player movement update:** speed/stride math in `src/player/movement/gaits.hpp`; per-frame integration and collision in `Game::updatePlayer` inside `src/engine/game.cpp`
- **Input bindings:** `src/core/bindings.{hpp,cpp}` (mapping table) and `src/core/platform.cpp` (polling & static checks)

## Wildlife Data-Driven Design

All 10 species share the same simulation, perception, animation, and finite-state brain logic in `src/wildlife/shared/`. Species-specific tuning is cleanly isolated without duplicating logic:

- `deer/red_deer.hpp` — `RedDeerStag`, `RedDeerHind`, `RedDeerCalf` (`WatchWalkRun`)
- `elephant/elephant.hpp` — `Elephant` (`StandGround`)
- `zebra/zebra.hpp` — `Zebra` (`HerdBolt`)
- `birds/birds.hpp` — `Heron` (`WaderStalk`), `Mallard` (`FlockSwim`), `Ptarmigan` (`SitTight`)
- `other_species/fox_and_hare.hpp` — `Fox` (`ObserveWithdraw`), `MountainHare` (`FreezeBolt`)

## CMake Target & Dependency Boundaries

`CMakeLists.txt` exposes `src/` as the include root through the `wl_common` interface library, so every `#include` names its subsystem explicitly (for example `#include "camera/optics/optics.hpp"`).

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

- **`wl_logic`** compiles with **zero OpenGL or GLFW dependencies**, allowing fast, deterministic unit testing of optics, focus, evaluation, wildlife perception/behaviour, navigation, controls, manifest loading, RNG, reserve rules, and PNG metadata.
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

Photograph capture (`src/camera/photography/capture.cpp`) executes a tiled, lens-jittered sub-frame accumulation job and runs a single full-frame develop pass (bloom, white balance, sensor noise, vignette) with no upscaling.
