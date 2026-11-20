# Runs the Sprint 2 verification battery against one build and prints a PASS/FAIL summary.
#
#   powershell -File tools\run_sprint2_regression.ps1 [-Exe D:\wl_build\sprint2\wildlens.exe] [-Tests D:\wl_build\sprint2\wl_tests.exe] [-Out evidence/sprint2/final]
#
# Every scenario is scripted (--auto): input-isolated, fixed 1/30 s simulation steps, deterministic. Run it with the machine
# otherwise idle; do not touch the keyboard or mouse while the game window is up (they are ignored, but the run is quicker).
param(
    [string]$Exe = "D:\wl_build\sprint2\wildlens.exe",
    [string]$Tests = "D:\wl_build\sprint2\wl_tests.exe",
    [string]$Out = "evidence/sprint2/final"
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ErrorActionPreference = 'Continue'
New-Item -ItemType Directory $Out -Force | Out-Null
$results = @()
function Record($name, $ok, $detail) { $script:results += [pscustomobject]@{ Check = $name; Result = $(if ($ok) { "PASS" } else { "FAIL" }); Detail = $detail } }
function Run($scenario, $dir, $extra) {
    New-Item -ItemType Directory $dir -Force | Out-Null
    & $Exe --auto $scenario --out $dir @extra 2>$null | Out-Null
    $code = $LASTEXITCODE
    Copy-Item wildlens.log "$dir/wildlens_run.log" -ErrorAction SilentlyContinue
    return $code
}
function LogLines($dir, $pat) { Select-String -Path "$dir/wildlens_run.log" -Pattern $pat | ForEach-Object { $_.Line -replace '^\[(info|ERROR)\] ', '' } }

# 1. Unit tests
$t = & $Tests 2>&1 | Out-String
$t | Set-Content "$Out/unit_tests.txt"
$m = [regex]::Match($t, '(\d+) checks, (\d+) failures')
Record "Unit tests" ($m.Success -and $m.Groups[2].Value -eq '0') $m.Value

# 2. Determinism: behaviour scenario three times, byte-identical state logs
$hashes = @()
foreach ($i in 1..3) { $c = Run "behaviour" "$Out/behaviour_run$i" @("--res", "1280", "720"); $hashes += (Get-FileHash "$Out/behaviour_run$i/behaviour_state.log").Hash }
Record "Behaviour scenario x3 identical" (($hashes | Select-Object -Unique).Count -eq 1) ($hashes[0].Substring(0, 16) + " x3")

# 3. Reserve: timed traversal + edges
$c = Run "route" "$Out/route" @("--res", "1280", "720")
$legs = @(LogLines "$Out/route" 'ROUTE leg'); $edges = @(LogLines "$Out/route" 'BOUNDARY')
$allReached = ($legs.Count -eq 6) -and (@($legs | Where-Object { $_ -match 'reached=1' }).Count -eq 6)
$edgesOk = ($edges.Count -eq 4) -and (@($edges | Where-Object { $_ -match 'insideReserve=1' -and $_ -match 'distanceToEdge=0\.0' }).Count -eq 4)
$st = Get-Content "$Out/route/route_state.log" | Select-String '^STEP'
$bad = @($st | Where-Object { $_ -notmatch 'playerInReserve=1 animalsOutsideReserve=0' }).Count
Record "Traversal: 6 objectives reached" $allReached "$($legs.Count) legs"
Record "Edges: player stops on the line (4/4)" $edgesOk "$($edges.Count) edges"
Record "Every logged step: player and all animals inside reserve" ($bad -eq 0 -and $st.Count -gt 0) "$($st.Count) steps, $bad outside"
$sc = LogLines "$Out/route" 'Scattered'
Record "Vegetation: none outside the reserve" ($sc -match ' 0 outside') ($sc -join ' ')

# 4. Navigation marker follow
$c = Run "tracking" "$Out/tracking" @("--res", "1280", "720")
$v = LogLines "$Out/tracking" 'TRACKING VERDICT'
Record "Tracking marker follows a fleeing animal" ($v -match 'PASS') (($v -join ' ') + " | " + ((LogLines "$Out/tracking" 'TRACKING frames') -join ' '))

# 5. Species reactions, twice, identical
$sh = @()
foreach ($i in 1..2) { $c = Run "species" "$Out/species_run$i" @("--res", "1280", "720"); $sh += (Get-FileHash "$Out/species_run$i/species_state.log").Hash }
$sp = @(LogLines "$Out/species_run1" 'SPECIES')
Record "Species test x2 identical" (($sh | Select-Object -Unique).Count -eq 1 -and $sp.Count -eq 9) ("$($sp.Count) runs, " + $sh[0].Substring(0, 16))
$sp | Set-Content "$Out/species_summary.txt"

# 6. Whole-game flow and evidence shots still work
$c = Run "flow" "$Out/flow" @(); Record "UI flow (menu, field, pause, journal, summary, resize, restart)" ($c -eq 0 -and (Test-Path "$Out/flow/flow_summary.png")) "exit $c"
$c = Run "evidence" "$Out/evidence" @(); Record "Evidence shots incl. photographs and review" ($c -eq 0 -and (Test-Path "$Out/evidence/06_photo_review.png")) "exit $c"
$d1 = (LogLines "$Out/evidence" 'CRASH')
Record "No crash entries in the log" ($d1.Count -eq 0) "$($d1.Count) crash lines"

$results | Format-Table -AutoSize | Out-String | Tee-Object "$Out/summary.txt"
if (@($results | Where-Object { $_.Result -eq 'FAIL' }).Count -eq 0) { Write-Host "ALL PASS"; exit 0 } else { Write-Host "SOME FAILED"; exit 1 }
