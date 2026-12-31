# WILDLENS — Project Overview

WILDLENS is a wildlife-photography simulator written in **C++20** with **OpenGL 4.5 Core** and **GLSL 4.50** for Windows.

The player explores a 2 km × 2 km Glen Affric–based reserve, locates wildlife through observation, tracking, maps, and proximity audio, approaches without unduly alarming the animals, operates a physically modelled interchangeable-lens camera, captures high-resolution photographs, and reviews the scored results in a field journal.

## Technology Stack

- **Language:** C++20 (strict standard, no extensions)
- **Graphics:** OpenGL 4.5 Core, GLSL 4.50
- **Build system:** CMake (3.24+), Ninja, GCC 16.2.0 (w64devkit / MinGW-w64); MSVC preset also provided (`vs2022`)
- **Vendored third-party libraries** (`third_party/`):
  - **GLFW** — windowing and input
  - **GLAD** — OpenGL 4.5 function loader
  - **GLM** — mathematics
  - **Dear ImGui** — HUD, menus, map UI, controls panel, and debug overlays
  - **meshoptimizer** — offline mesh optimization in the asset cooker
  - **stb** — PNG writing and image utilities
  - **cgltf** — glTF 2.0 loading in the asset cooker
  - **miniaudio** — spatial audio playback and mixing

## Major Systems

| System | Summary |
|---|---|
| **Reserve & Environment** | Real-world Copernicus DEM terrain with erosion and Sentinel-2 land cover masks (`cache/terrain.bin`), 60,447+ scattered trees/vegetation/rocks with LODs and impostors, animated grass, water plane with planar reflections, procedural sky and clouds, fixed daylight sun, and three weather presets. |
| **Wildlife** | 10 playable species (red deer stag/hind/calf, red fox, mountain hare, grey heron, mallard flock, ptarmigan, African elephant, plains zebra). Shared perception/disturbance model, finite-state behaviour brain with species-specific tuning profiles, skeletal animation with runtime rig analysis, head-look, and flock/herd alarm propagation. |
| **Player & Navigation** | Walk (2.5 m/s), sprint (6.5 m/s), crouch (0.85 m/s), and raised-camera stealth gait (1.05 m/s); obstacle feeler steering; compass, minimap (heading-up / north-up), interactive full map, A* pathfinding utility, nearby wildlife list, and live target tracking (`T` / `G`). |
| **Camera & Photography** | Interchangeable lenses, exposure triangle (shutter, aperture, ISO, exposure comp, white balance, exposure modes), thin-lens circle of confusion and optical depth of field, **manual one-shot focus (`F`)** using a 5×5 median depth probe (no autofocus, no target lock), fine focus ring (`,` / `.`), tiled lens-jittered sub-frame accumulation at 1800×1200, 3000×2000, or 3840×2560, transparent scoring, and PNG metadata embedding. |
| **Audio** | 28 loaded wildlife call recordings plus ambient audio via miniaudio with distance attenuation, terrain occlusion, spatial panning, call scheduling, and global mute (`K`). |
| **UI** | Title menu, live viewfinder HUD, photo review screen, field journal with species field notes and credits, minimap/full map, controls reference panel (`H` / `F1`), pause menu, summary screen, and performance overlay (`F3`). |
| **Testing & Tooling** | Headless unit-test suite (`wl_tests.exe`, 7,748 checks covering pure logic, mixer, asset integrity, rigs, licences, and focus model), offline asset cooker (`wl_cook.exe`), scripted `--auto` scenario runner, and PowerShell regression/packaging scripts in `tools/`. |

## Key Project Constraints & Preservation Notes

- Original assets live in `assets/`, source cooking inputs in `assets_src/`, shaders in `shaders/`, and vendored dependencies in `third_party/`.
- Large raw source scans (such as `pine_tree_01.bin`, 949 MB) are stored in the external mirror configured in `assets_src/EXTERNAL_SOURCES.txt` (`D:\wl_archive\WILDLENS_assets_src`) and read automatically by `wl_cook.exe` when recooking.
- Licence and credit information is preserved in `assets/models/CREDITS.md`, `assets/audio/CREDITS.md`, `assets/manifest.csv`, and in-game inside the field journal.

## Further Documentation

- [ARCHITECTURE.md](ARCHITECTURE.md) — source directory layout, subsystem responsibilities, and dependency boundaries
- [BUILD_AND_RUN.md](BUILD_AND_RUN.md) — toolchain, CMake build, test, cooking, and launch commands
- [CONTROLS.md](CONTROLS.md) — complete input bindings verified from `src/core/bindings.cpp`
- [CLAUDE.md](../CLAUDE.md) — historical project log, full specification archive, and detailed engineering notes
