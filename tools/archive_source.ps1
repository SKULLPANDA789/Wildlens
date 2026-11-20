# Verifies or restores the large source scans that were moved out of assets_src/ into an external archive.
#
#   powershell -File tools\archive_source.ps1 -Verify    # SHA-256 of every archived file against assets_src\ARCHIVE_MANIFEST.csv
#   powershell -File tools\archive_source.ps1 -Restore   # copy the archived files back into assets_src\ (hash-checked); the project is then self-contained again
#
# assets_src\ARCHIVE_MANIFEST.csv lists each archived file: RelativePath (relative to the project root, as it was), Bytes, Sha256.
# The archive folder mirrors the layout of assets_src\ and is named in assets_src\EXTERNAL_SOURCES.txt (or the WL_ASSET_ARCHIVE
# environment variable). wl_cook reads missing glTF buffers from there (tools\cook\cook_main.cpp, externalSourceRoot()).
param([switch]$Verify, [switch]$Restore)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$manifest = "assets_src\ARCHIVE_MANIFEST.csv"
if (-not (Test-Path $manifest)) { Write-Host "No ${manifest}: nothing was archived."; exit 0 }
$archive = $env:WL_ASSET_ARCHIVE
if (-not $archive) { $archive = (Get-Content "assets_src\EXTERNAL_SOURCES.txt" | Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | Select-Object -First 1) }
if (-not $archive) { Write-Host "FAIL: no archive folder configured (assets_src\EXTERNAL_SOURCES.txt or WL_ASSET_ARCHIVE)"; exit 1 }
$archive = $archive.Trim()
$bad = 0
foreach ($row in Import-Csv $manifest) {
    $rel = $row.RelativePath                                     # e.g. assets_src\trees\pine_tree_01\pine_tree_01.bin
    $inner = $rel.Substring('assets_src\'.Length)
    $src = Join-Path $archive $inner
    $dst = Join-Path $root $rel
    if (-not (Test-Path -LiteralPath $src)) { Write-Host "FAIL missing in archive: $src"; $bad++; continue }
    $len = (Get-Item -LiteralPath $src).Length
    $h = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    if ($len -ne [int64]$row.Bytes -or $h -ne $row.Sha256) { Write-Host "FAIL hash or size differs: $src (size $len, sha256 $h)"; $bad++; continue }
    Write-Host "OK   archive copy verified: $inner ($len bytes, sha256 $($h.Substring(0,16))...)"
    if ($Restore) {
        if (Test-Path -LiteralPath $dst) { Write-Host "SKIP already in the project: $rel" }
        else {
            New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
            Copy-Item -LiteralPath $src -Destination $dst
            $h2 = (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash
            if ($h2 -ne $row.Sha256) { Write-Host "FAIL restored copy differs: $dst"; $bad++ } else { Write-Host "OK   restored to $rel (the archive copy is left in place)" }
        }
    }
}
if ($bad -eq 0) { Write-Host "ARCHIVE OK"; exit 0 } else { Write-Host "ARCHIVE PROBLEM ($bad)"; exit 1 }
