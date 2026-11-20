# Builds WILDLENS with a portable MinGW-w64 toolchain when Visual Studio is not installed.
#
# Toolchain used for the Sprint 2 verification (no admin rights, no install; everything lives outside the project):
#   D:\wl_toolchain\w64devkit  - GCC 16.2.0 (w64devkit 2.11.0, https://github.com/skeeto/w64devkit)
#   D:\wl_toolchain\venv       - CMake and Ninja from PyPI (python -m venv ...; pip install cmake ninja)
#
# The official build path is still `cmake --preset vs2022` (MSVC); this script does not replace it. A binary built here
# is a GCC build, not an MSVC build, and reports must say so.
#
# Usage:  powershell -File tools\build_mingw.ps1 [-BuildDir D:\wl_build\sprint2] [-Target wildlens]
param(
    [string]$BuildDir = "D:\wl_build\sprint2",
    [string]$Toolchain = "D:\wl_toolchain",
    [string]$Config = "Release",
    [string]$Target = ""
)
$ErrorActionPreference = 'Stop'
$env:PATH = "$Toolchain\w64devkit\bin;$Toolchain\venv\Scripts;" + $env:PATH
$src = Split-Path -Parent $PSScriptRoot

# Setting CMAKE_CXX_STANDARD_LIBRARIES replaces CMake's default Windows library list, so it is repeated here with
# dbghelp (used by the crash handler in src/main.cpp; MSVC gets it from a #pragma that GCC ignores) and winmm appended.
$libs = "-lkernel32 -luser32 -lgdi32 -lwinspool -lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32 -lwinmm -ldbghelp"

cmake -S $src -B $BuildDir -G Ninja "-DCMAKE_BUILD_TYPE=$Config" -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ `
    "-DCMAKE_EXE_LINKER_FLAGS=-static" "-DCMAKE_CXX_STANDARD_LIBRARIES=$libs" "-DCMAKE_C_STANDARD_LIBRARIES=$libs"
if ($LASTEXITCODE -ne 0) { throw "configure failed" }

if ($Target) { cmake --build $BuildDir -j 8 --target $Target } else { cmake --build $BuildDir -j 8 }
if ($LASTEXITCODE -ne 0) { throw "build failed" }
Write-Host "Built into $BuildDir. Run from the project root, e.g.:  $BuildDir\wildlens.exe"
