# Builds the portable WILDLENS package: one folder with the game and everything it reads at run time, zipped.
#
#   powershell -File tools\package_release.ps1 -BuildDir D:\wl_build\release1 [-OutDir D:\WILDLENS_release] [-Name WILDLENS_2026-11-17]
#
# The folder holds: wildlens.exe (static GCC build: only Windows system DLLs, OpenGL from the graphics driver), assets\ (models, textures,
# sounds, terrain data, manifest and the CC BY credits), shaders\, cache\terrain.bin (the terrain cache, so the first start does not
# rebuild it), photos\ (where the player's photographs go), licenses\ (third-party library notices), README.txt and FILES_SHA256.txt.
# Nothing in the project is changed; the package is written outside it.
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [string]$OutDir = "D:\WILDLENS_release",
    [string]$Name = "WILDLENS_" + (Get-Date -Format "yyyy-MM-dd")
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $OutDir "WILDLENS"
$zip = Join-Path $OutDir "$Name.zip"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force $stage | Out-Null

Copy-Item (Join-Path $BuildDir "wildlens.exe") $stage
Copy-Item -Recurse (Join-Path $root "assets") $stage
Copy-Item -Recurse (Join-Path $root "shaders") $stage
New-Item -ItemType Directory -Force (Join-Path $stage "cache") | Out-Null
Copy-Item (Join-Path $root "cache\terrain.bin") (Join-Path $stage "cache")
New-Item -ItemType Directory -Force (Join-Path $stage "photos") | Out-Null
Set-Content -Encoding ascii (Join-Path $stage "photos\(your photographs are saved here).txt") "WILDLENS saves every photograph you take into this folder as a PNG file."

# Third-party notices (the MIT, zlib and similar licences require them next to the binary).
$lic = Join-Path $stage "licenses"
New-Item -ItemType Directory -Force $lic | Out-Null
$tp = Join-Path $root "third_party"
Copy-Item "$tp\glfw\LICENSE.md" "$lic\GLFW_LICENSE.md"
Copy-Item "$tp\imgui\LICENSE.txt" "$lic\DearImGui_LICENSE.txt"
Copy-Item "$tp\glm\copying.txt" "$lic\GLM_copying.txt"
Copy-Item "$tp\cgltf\LICENSE" "$lic\cgltf_LICENSE.txt"
Copy-Item "$tp\meshoptimizer\LICENSE.md" "$lic\meshoptimizer_LICENSE.md"
Copy-Item "$tp\miniaudio\LICENSE" "$lic\miniaudio_LICENSE.txt"
$stbLines = Get-Content "$tp\stb\stb_image.h"
$i = [array]::IndexOf($stbLines, ($stbLines | Where-Object { $_ -match 'This software is available under 2 licenses' } | Select-Object -First 1))
($stbLines[($i - 1)..($stbLines.Count - 1)] -join "`r`n") | Set-Content -Encoding ascii "$lic\stb_LICENSE.txt"
"glad 2.0.8 generated OpenGL loader. SPDX-License-Identifier: (WTFPL OR CC0-1.0) AND Apache-2.0 (Khronos specification parts)." | Set-Content -Encoding ascii "$lic\glad_LICENSE.txt"
Copy-Item (Join-Path $root "assets\models\CREDITS.md") "$lic\ANIMAL_MODELS_CREDITS.md"
Copy-Item (Join-Path $root "assets\audio\CREDITS.md") "$lic\AUDIO_CREDITS.md"

$releaseReadme = Join-Path $PSScriptRoot "release_README.txt"
if (Test-Path $releaseReadme) {
    Copy-Item $releaseReadme (Join-Path $stage "README.txt")
} elseif (Test-Path (Join-Path $root "README.md")) {
    Copy-Item (Join-Path $root "README.md") (Join-Path $stage "README.txt")
}

# Integrity list of every file, then the ZIP (the folder WILDLENS\ is the top entry).
$files = Get-ChildItem -Recurse -File $stage | Sort-Object FullName
$lines = foreach ($f in $files) { "{0}  {1,12}  {2}" -f (Get-FileHash $f.FullName -Algorithm SHA256).Hash, $f.Length, $f.FullName.Substring($stage.Length + 1) }
$lines | Set-Content -Encoding ascii (Join-Path $stage "FILES_SHA256.txt")
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [IO.Compression.CompressionLevel]::Optimal, $true)
$zi = Get-Item $zip
"package: $stage ($($files.Count + 1) files, {0:N1} MiB)" -f (($files | Measure-Object Length -Sum).Sum / 1MB)
"zip:     $zip ({0:N1} MiB)" -f ($zi.Length / 1MB)
"sha256:  $((Get-FileHash $zip).Hash)"
