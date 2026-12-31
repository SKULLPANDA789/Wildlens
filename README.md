# WILDLENS

A wildlife-photography simulator built in **C++20**, **OpenGL 4.5 Core**, and **GLSL 4.50** for Windows.

Explore a 2 km × 2 km Scottish Highland reserve, locate 10 wildlife species (red deer stag/hind/calf, red fox, mountain hare, grey heron, mallard, ptarmigan, African elephant, and plains zebra), approach carefully, operate a physically modelled interchangeable-lens camera with manual one-shot focus and optical depth of field, capture high-resolution photographs, and review scored results in your field journal.

## Documentation

- [Project Overview](docs/PROJECT_OVERVIEW.md) — purpose, technology stack, major systems, and preservation notes
- [Architecture](docs/ARCHITECTURE.md) — source tree layout (`animals/`, `camera/`, `vegetation/`, `world/`, etc.), dependencies, and CMake targets
- [Build and Run](docs/BUILD_AND_RUN.md) — toolchain setup, build commands, tests, CLI flags, and launching
- [Controls](docs/CONTROLS.md) — complete key and mouse bindings verified from source
- [CLAUDE.md](CLAUDE.md) — historical engineering log, specifications, and evidence index

## Quick Start (GCC + Ninja)

```powershell
# Build into a clean directory
powershell -ExecutionPolicy Bypass -File tools\build_mingw.ps1 -BuildDir D:\wl_build\reorg_verify

# Run unit tests (7,748 checks)
D:\wl_build\reorg_verify\wl_tests.exe

# Launch the game
D:\wl_build\reorg_verify\wildlens.exe
```

See [docs/BUILD_AND_RUN.md](docs/BUILD_AND_RUN.md) for CTest commands, CLI flags, and asset cooking instructions.
