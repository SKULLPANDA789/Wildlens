# Runs the Sprint 2 battery plus the Sprint 3 checks (birds, navigation verification, photography) against one build.
#
#   powershell -File tools\run_sprint3_regression.ps1 [-Exe D:\wl_build\sprint3\wildlens.exe] [-Tests D:\wl_build\sprint3\wl_tests.exe]
#                                                       [-Out evidence/overnight/final/regression] [-IncludePhotoTest]
#
# Every scenario is scripted (--auto): input-isolated, fixed 1/30 s steps, deterministic. -IncludePhotoTest adds the three-size
# photography acceptance run (about 10 minutes on an Intel UHD). The owner's wildlens.log is restored at the end.
param(
    [string]$Exe = "D:\wl_build\sprint3\wildlens.exe",
    [string]$Tests = "D:\wl_build\sprint3\wl_tests.exe",
    [string]$Out = "evidence/overnight/final/regression",
    [switch]$IncludePhotoTest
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

# 2. Determinism: behaviour scenario three times, identical state logs
$hashes = @()
foreach ($i in 1..3) { $c = Run "behaviour" "$Out/behaviour_run$i" @("--res", "1280", "720"); $hashes += (Get-FileHash "$Out/behaviour_run$i/behaviour_state.log").Hash }
Record "Behaviour scenario x3 identical" (($hashes | Select-Object -Unique).Count -eq 1) ($hashes[0].Substring(0, 16) + " x3")

# 3. Reserve traversal and edges
$c = Run "route" "$Out/route" @("--res", "1280", "720")
$legs = @(LogLines "$Out/route" 'ROUTE leg'); $edges = @(LogLines "$Out/route" 'BOUNDARY')
Record "Traversal: 6 objectives reached" (($legs.Count -eq 6) -and (@($legs | Where-Object { $_ -match 'reached=1' }).Count -eq 6)) "$($legs.Count) legs"
Record "Edges: player stops on the line (4/4)" (($edges.Count -eq 4) -and (@($edges | Where-Object { $_ -match 'insideReserve=1' -and $_ -match 'distanceToEdge=0\.0' }).Count -eq 4)) "$($edges.Count) edges"
$st = Get-Content "$Out/route/route_state.log" | Select-String '^STEP'
$bad = @($st | Where-Object { $_ -notmatch 'playerInReserve=1 animalsOutsideReserve=0' }).Count
Record "Every logged step: player and all animals inside reserve" ($bad -eq 0 -and $st.Count -gt 0) "$($st.Count) steps, $bad outside"
$sc = LogLines "$Out/route" 'Scattered'
Record "Vegetation: none outside the reserve" ($sc -match ' 0 outside') ($sc -join ' ')

# 4. Navigation marker follow, and the UI verification (keys, map clicks, resize)
$c = Run "tracking" "$Out/tracking" @("--res", "1280", "720")
$v = LogLines "$Out/tracking" 'TRACKING VERDICT'
Record "Tracking marker follows a fleeing animal" ($v -match 'PASS') ($v -join ' ')
$c = Run "navverify" "$Out/navverify" @("--res", "1280", "720")
$nv = LogLines "$Out/navverify" 'NAVVERIFY'
$nvSum = $nv | Where-Object { $_ -match 'summary' }
$nvFail = @($nv | Where-Object { $_ -cmatch '^NAVVERIFY FAIL' }).Count   # case-sensitive: the summary line says "0 failed"
Record "Navigation UI verification (T, N, X, M, clicks, resize)" ($nvSum -match '0 failed' -and $nvFail -eq 0 -and $c -eq 0) ($nvSum -join ' ')
$nv | Set-Content "$Out/navverify_summary.txt"

# 5. Species reactions (deer, hare, fox), twice, identical
$sh = @()
foreach ($i in 1..2) { $c = Run "species" "$Out/species_run$i" @("--res", "1280", "720"); $sh += (Get-FileHash "$Out/species_run$i/species_state.log").Hash }
$sp = @(LogLines "$Out/species_run1" 'SPECIES')
Record "Species test x2 identical (deer, hare, fox)" (($sh | Select-Object -Unique).Count -eq 1 -and $sp.Count -eq 9) ("$($sp.Count) runs, " + $sh[0].Substring(0, 16))
$sp | Set-Content "$Out/species_summary.txt"

# 5b. Deer, hare, fox: the same per-frame ground-contact and bounds checks the birds get
$c = Run "mammals" "$Out/mammals" @("--res", "1280", "720")
$ml = @(LogLines "$Out/mammals" 'BIRDS (RedDeerHind|MountainHare|Fox) ')
$mviol = @($ml | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|insideObstacle=[1-9]' }).Count
Record "Deer, hare, fox: no floating, burying, leaving the reserve or obstacle overlap" ($ml.Count -eq 9 -and $mviol -eq 0) "$($ml.Count) runs, $mviol with a violation"
$ml | Set-Content "$Out/mammals_summary.txt"

# 6. Heron, mallard flock, ptarmigan: reactions, ground-contact checks, flock coherence
$bh = @()
foreach ($i in 1..2) { $c = Run "birds" "$Out/birds_run$i" @("--res", "1280", "720"); $bh += (Get-FileHash "$Out/birds_run$i/birds_state.log").Hash }
$bl = @(LogLines "$Out/birds_run1" 'BIRDS (Heron|Mallard|Ptarmigan) ')
Record "Birds test x2 identical" (($bh | Select-Object -Unique).Count -eq 1 -and $bl.Count -eq 9) ("$($bl.Count) runs, " + $bh[0].Substring(0, 16))
$viol = @($bl | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|wadingTooDeep=[1-9]|duckOnLand=[1-9]|insideObstacle=[1-9]' }).Count
Record "Birds: no floating, burying, leaving the reserve, deep wading, duck on land, obstacle overlap" ($viol -eq 0) "$viol of $($bl.Count) runs with a violation"
$flock = @($bl | Where-Object { $_ -match 'Mallard\s+walk' -and $_ -match 'tookOff=6' -and $_ -match 'takeoffSpread=0\.[0-4]' })
Record "Mallard flock flushes together (walk approach: 6/6 within 0.5 s)" ($flock.Count -eq 1) (($bl | Where-Object { $_ -match 'Mallard\s+walk' }) -join ' ')
$bl | Set-Content "$Out/birds_summary.txt"

# 7. Whole-game flow and evidence shots
$c = Run "flow" "$Out/flow" @(); Record "UI flow (menu, field, pause, journal, summary, resize, restart)" ($c -eq 0 -and (Test-Path "$Out/flow/flow_summary.png")) "exit $c"
$c = Run "evidence" "$Out/evidence" @(); Record "Evidence shots incl. photographs and review" ($c -eq 0 -and (Test-Path "$Out/evidence/06_photo_review.png")) "exit $c"
$d1 = (LogLines "$Out/evidence" 'CRASH')
Record "No crash entries in the log" ($d1.Count -eq 0) "$($d1.Count) crash lines"

# 8. Photography acceptance (long)
if ($IncludePhotoTest) {
    $c = Run "phototest" "$Out/phototest" @("--res", "1280", "720")
    $pl = @(LogLines "$Out/phototest" 'PHOTOTEST size=')
    $ok = ($pl.Count -ge 4) -and (@($pl | Where-Object { $_ -match 'dimsOk=1 pngValid=1 metadataOk=1' -and $_ -match 'contentOk=1' }).Count -eq $pl.Count)
    Record "Photography: every size decodes at its dimensions with metadata and content" $ok "$($pl.Count) photographs"
    $cx = LogLines "$Out/phototest" 'PHOTOTEST cancel'
    Record "Photography: cancel works and the second begin is refused" ($cx -match 'secondBeginRefused=1' -and $cx -match 'cancelled=1' -and $cx -match 'resultReady=0') ($cx -join ' ')
    $sm = LogLines "$Out/phototest" 'PHOTOTEST seam'
    Record "Photography: tiled render matches a single render (no seam signature)" ($sm -match 'mean\|diff\|=[0-3]\.') ($sm -join ' ')
}

# Restore the owner's log
if (Test-Path backup_pre_sprint2\wildlens.log) { Copy-Item backup_pre_sprint2\wildlens.log wildlens.log -Force }
$results | Format-Table -AutoSize | Out-String | Tee-Object "$Out/summary.txt"
if (@($results | Where-Object { $_.Result -eq 'FAIL' }).Count -eq 0) { Write-Host "ALL PASS"; exit 0 } else { Write-Host "SOME FAILED"; exit 1 }
