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
- **Simulation:** clock, weather state, deterministic random sources.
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

Keep simulation state independent of rendering frame rate. Use a fixed or controlled simulation timestep where appropriate, with interpolation for rendering. Use deterministic seeds for procedural placement and reproducible tests. Time-of-day and weather should be explicit state, not arbitrary shader-only effects disconnected from the world.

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
