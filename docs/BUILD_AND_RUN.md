# WILDLENS — Build and Run Guide

All commands below assume the working directory is the project root:

```text
D:\WILDLENS_OPTIMAL_CLAUDE_SPEC
```

## Prerequisites & Toolchain

The primary verified build environment uses a portable MinGW-w64 toolchain outside the project directory (no MSVC install or admin rights required):

- **GCC / G++:** 16.2.0 (`D:\wl_toolchain\w64devkit\bin\gcc.exe`, `g++.exe`)
- **CMake:** 4.4.4 (`D:\wl_toolchain\venv\Scripts\cmake.exe`)
- **Ninja:** 1.13.2 (`D:\wl_toolchain\venv\Scripts\ninja.exe`)
- **CTest:** 4.4.4 (`D:\wl_toolchain\venv\Scripts\ctest.exe`)
- **Hardware requirement:** Windows with an OpenGL 4.5 Core capable GPU driver.

All C/C++ third-party libraries are vendored under `third_party/`. `CMakePresets.json` also provides a `vs2022` preset for Visual Studio 2022 (MSVC), though release verification is performed with the GCC toolchain.

## Configure & Build (GCC + Ninja)

Use the helper script to build into a clean directory outside `build_release_gcc`:

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_mingw.ps1 -BuildDir D:\wl_build\reorg_verify
```

To build a single target (`wildlens`, `wl_tests`, or `wl_cook`), pass `-Target`:

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_mingw.ps1 -BuildDir D:\wl_build\reorg_verify -Target wl_tests
```

Manual equivalent:

```powershell
$env:PATH = "D:\wl_toolchain\w64devkit\bin;D:\wl_toolchain\venv\Scripts;" + $env:PATH
$libs = "-lkernel32 -luser32 -lgdi32 -lwinspool -lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32 -lwinmm -ldbghelp"

cmake -S . -B D:\wl_build\reorg_verify -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=gcc `
  -DCMAKE_CXX_COMPILER=g++ `
  "-DCMAKE_EXE_LINKER_FLAGS=-static" `
  "-DCMAKE_CXX_STANDARD_LIBRARIES=$libs" `
  "-DCMAKE_C_STANDARD_LIBRARIES=$libs"

cmake --build D:\wl_build\reorg_verify -j 8
```

This produces three executables inside the build directory:

- `wildlens.exe` — main game (Windows GUI subsystem; logs to `wildlens.log`)
- `wl_tests.exe` — unit-test suite
- `wl_cook.exe` — offline asset cooker

## Run Tests

Run the unit-test executable directly from the project root (it reads `assets/`):

```powershell
D:\wl_build\reorg_verify\wl_tests.exe
```

Or run the registered test via CTest:

```powershell
$env:PATH = "D:\wl_toolchain\w64devkit\bin;D:\wl_toolchain\venv\Scripts;" + $env:PATH
ctest --test-dir D:\wl_build\reorg_verify --output-on-failure
```

Expected result: **`7748 checks, 0 failures`** (exit code `0`).

## Launch the Game

```powershell
D:\wl_build\reorg_verify\wildlens.exe
```

The baseline verified release binary remains intact at:

```powershell
D:\WILDLENS_OPTIMAL_CLAUDE_SPEC\build_release_gcc\wildlens.exe
```

At startup, `findDataRoot()` checks the executable's own folder (and parent) first, then the current working directory (and parents), then the compiled-in `WL_ROOT`. On integrated Intel GPUs, a normal interactive launch automatically selects the Extra Low preset (changeable in the menu) and opens maximized.

### Command-Line Flags

| Flag | Description |
|---|---|
| `--res W H` | Fixed window size (disables default maximized launch) |
| `--quality 0\|1\|2` | Preset: `0` Low, `1` Medium, `2` High |
| `--extra-low` | Extra Low preset (half internal resolution, shorter LODs, thinner grass) |
| `--render-scale S` | Override internal resolution scale fraction (measurement) |
| `--photo-res 0\|1\|2` | Initial photograph size: `0` 1800×1200, `1` 3000×2000, `2` 3840×2560 |
| `--fullscreen` | Launch fullscreen |
| `--seed N` | Deterministic simulation seed (default `20261108`) |
| `--perf SECONDS` | Run automated performance timing |
| `--auto NAME` | Run a scripted, input-isolated scenario |
| `--out DIR` | Output directory for scripted scenario artifacts (default `evidence`) |

### Available Scripted Scenarios (`--auto NAME`)

`evidence`, `daylight`, `route`, `reservetour`, `tracking`, `species`, `birds`, `mammals`, `qualitycompare`, `phototest`, `navshots`, `navverify`, `safari`, `audiotest`, `controlsui`, `movetest`, `navtest`, `safarispecies`, `zebrapose`, `wildlifeshots`, `focustest`, `flockflush`, `safarimammals`, `saferoute`, `saferoute_sprint`, `determinism`, `behaviour`, `flow`, `animqa`.

> Note: Running `wildlens.exe` overwrites `wildlens.log` in the data root. Back up the owner's `wildlens.log` before running automated checks if you need to preserve it.

## Offline Asset Cooking

```powershell
D:\wl_build\reorg_verify\wl_cook.exe assets_src <scratch_output_dir> [stage]
```

Always cook into a scratch directory and compare before replacing files under `assets/`. Large raw source scans (such as `pine_tree_01.bin`) are resolved via `assets_src/EXTERNAL_SOURCES.txt`.

## Regression & Packaging Scripts

- `tools\run_safari_regression.ps1 -IncludePhotoTest -CheckArchive -Exe <path> -Out <dir>` — full regression suite (41 checks)
- `tools\run_overnight_scenario.ps1 -Scenario <name> -Out <dir>` — single scripted scenario helper
- `tools\package_release.ps1 -BuildDir <dir>` — builds portable release ZIP
