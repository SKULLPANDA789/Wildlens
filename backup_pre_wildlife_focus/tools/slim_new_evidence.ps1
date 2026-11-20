# Keeps the evidence produced by the daylight / slimming task from undoing the slimming (it was 663 MB, mostly PNG).
#   1. byte-identical PNG duplicates inside evidence\daylight_slimming: removed after re-hashing the file and its canonical copy
#      (plan: evidence\daylight_slimming\new_evidence_dedupe_plan.csv, canonical copy = the one in the most authoritative folder);
#   2. the remaining PNGs of regression_pre_cleanup and repeat_check: moved to D:\wl_archive (hash-verified before the original is deleted);
#      their logs, summaries and the pixel-comparison CSVs stay in the project.
# Everything is logged to evidence\daylight_slimming\new_evidence_cleanup_log.csv; removed duplicates are added to removed_duplicates_index.csv.
param([string]$Archive = 'D:\wl_archive', [switch]$SkipDedupe, [string[]]$ArchiveDirs = @('regression_pre_cleanup', 'repeat_check'), [string[]]$ArchiveFiles = @())
$ArchiveDirs = @($ArchiveDirs | ForEach-Object { $_ -split ',' } | Where-Object { $_ })     # powershell -File passes "a,b" as one string
$ArchiveFiles = @($ArchiveFiles | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$slim = 'evidence\daylight_slimming'
$log = "$slim\new_evidence_cleanup_log.csv"
function Hash($p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash }
function Log($p, $a, $r, $d) { [pscustomobject]@{ Time = (Get-Date).ToString('s'); Path = $p; Action = $a; Result = $r; Detail = $d } | Export-Csv $log -Append -NoTypeInformation }

# 1. exact duplicates
$n = 0; $bytes = [int64]0
foreach ($r in $(if ($SkipDedupe) { @() } else { Import-Csv "$slim\new_evidence_dedupe_plan.csv" })) {
    if (-not (Test-Path -LiteralPath $r.Path)) { Log $r.Path 'REMOVED' 'SKIPPED' 'already absent'; continue }
    if (-not (Test-Path -LiteralPath $r.Canonical)) { Log $r.Path 'REMOVED' 'REFUSED' "canonical copy missing: $($r.Canonical)"; continue }
    if ((Hash $r.Path) -ne $r.Sha -or (Hash $r.Canonical) -ne $r.Sha) { Log $r.Path 'REMOVED' 'REFUSED' 'hash differs from the plan'; continue }
    Remove-Item -LiteralPath $r.Path -Force
    [pscustomobject]@{ RemovedPath = $r.Path; CanonicalPath = $r.Canonical; Sha256 = $r.Sha; Bytes = $r.Bytes } | Export-Csv "$slim\removed_duplicates_index.csv" -Append -NoTypeInformation
    Log $r.Path 'REMOVED' 'VERIFIED' "identical to $($r.Canonical)"
    $n++; $bytes += [int64]$r.Bytes
}
"duplicates removed: $n files, $([math]::Round($bytes / 1MB, 1)) MB"

# 2. archive the remaining PNGs of two superseded folders
$moved = 0; $mbytes = [int64]0
$todo = @()
foreach ($dir in $ArchiveDirs) { if (Test-Path "$slim\$dir") { $todo += Get-ChildItem "$slim\$dir" -Recurse -File -Filter *.png | ForEach-Object { [pscustomobject]@{ F = $_; Dir = $dir; Base = (Resolve-Path "$slim\$dir").Path } } } }
foreach ($fp in $ArchiveFiles) { if (Test-Path "$slim\$fp") { $it = Get-Item "$slim\$fp"; $todo += [pscustomobject]@{ F = $it; Dir = (Split-Path $fp -Parent); Base = (Resolve-Path (Split-Path "$slim\$fp" -Parent)).Path } } }
foreach ($t in $todo) {
    $f = $t.F
    $dir = $t.Dir -replace '\\', '_'
    $rel = $f.FullName.Substring($root.Length + 1)
    $dest = Join-Path $Archive ("evidence_daylight_$dir\" + $f.FullName.Substring($t.Base.Length + 1))
    New-Item -ItemType Directory -Force (Split-Path -Parent $dest) | Out-Null
    $h = Hash $f.FullName
    Copy-Item -LiteralPath $f.FullName -Destination $dest -Force
    if ((Hash $dest) -ne $h) { Log $rel 'ARCHIVED' 'REFUSED' "archive copy differs: $dest"; continue }
    Remove-Item -LiteralPath $f.FullName -Force
    Log $rel 'ARCHIVED' 'VERIFIED' "archive: $dest sha256 $h"
    $moved++; $mbytes += $f.Length
}
"png archived: $moved files, $([math]::Round($mbytes / 1MB, 1)) MB"
# remove folders left empty
foreach ($d in Get-ChildItem $slim -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending) { if (-not (Get-ChildItem -LiteralPath $d.FullName -Force | Select-Object -First 1)) { Remove-Item -LiteralPath $d.FullName -Force } }
