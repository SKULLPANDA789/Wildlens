# Full regression for the fixed-daylight / slimmed project: the Sprint 3 battery plus the daylight checks.
#
#   powershell -File tools\run_daylight_regression.ps1 [-Exe D:\wl_build\daylight\wildlens.exe] [-Tests D:\wl_build\daylight\wl_tests.exe]
#                                                       [-Out evidence/daylight_slimming/regression] [-IncludePhotoTest] [-CheckArchive]
#
# Every scenario is scripted (--auto): input-isolated, fixed 1/30 s steps, deterministic. -IncludePhotoTest adds the three-size
# photography acceptance run (about 10 minutes on an Intel UHD). -CheckArchive also verifies the relocated source scan (SHA-256).
# The owner's wildlens.log is restored at the end and compared with its audited hash.
param(
    [string]$Exe = "D:\wl_build\daylight\wildlens.exe",
    [string]$Tests = "D:\wl_build\daylight\wl_tests.exe",
    [string]$Out = "evidence/daylight_slimming/regression",
    [switch]$IncludePhotoTest,
    [switch]$CheckArchive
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
"exe: $Exe`nsha256: $((Get-FileHash $Exe).Hash)`nstarted: $(Get-Date -Format s)" | Set-Content "$Out/run_info.txt"

# 1. Unit tests
$t = & $Tests 2>&1 | Out-String
$t | Set-Content "$Out/unit_tests.txt"
$m = [regex]::Match($t, '(\d+) checks, (\d+) failures')
Record "Unit tests" ($m.Success -and $m.Groups[2].Value -eq '0') $m.Value

# 2. Fixed daylight: same sun at every start, in every weather, after 3 simulated hours; weather still differs; screenshots taken
$c = Run "daylight" "$Out/daylight" @("--res", "1280", "720")
$dl = LogLines "$Out/daylight" 'DAYLIGHT VERDICT'
$dshots = @(Get-ChildItem "$Out/daylight" -Filter "d?_*.png" -ErrorAction SilentlyContinue).Count
Record "Daylight: sun fixed (all weathers, 3 h of play), daylight elevation, weather still varies" (($dl -match 'PASS') -and $c -eq 0 -and $dshots -eq 6) (($dl -join ' ') + " / $dshots screenshots")

# 3. Determinism: behaviour scenario three times, identical state logs
$hashes = @()
foreach ($i in 1..3) { $c = Run "behaviour" "$Out/behaviour_run$i" @("--res", "1280", "720"); $hashes += (Get-FileHash "$Out/behaviour_run$i/behaviour_state.log").Hash }
Record "Behaviour scenario x3 identical" (($hashes | Select-Object -Unique).Count -eq 1) ($hashes[0].Substring(0, 16) + " x3")

# 4. Reserve traversal and edges
$c = Run "route" "$Out/route" @("--res", "1280", "720")
$legs = @(LogLines "$Out/route" 'ROUTE leg'); $edges = @(LogLines "$Out/route" 'BOUNDARY')
Record "Traversal: 6 objectives reached" (($legs.Count -eq 6) -and (@($legs | Where-Object { $_ -match 'reached=1' }).Count -eq 6)) "$($legs.Count) legs"
Record "Edges: player stops on the line (4/4)" (($edges.Count -eq 4) -and (@($edges | Where-Object { $_ -match 'insideReserve=1' -and $_ -match 'distanceToEdge=0\.0' }).Count -eq 4)) "$($edges.Count) edges"
$st = Get-Content "$Out/route/route_state.log" | Select-String '^STEP'
$bad = @($st | Where-Object { $_ -notmatch 'playerInReserve=1 animalsOutsideReserve=0' }).Count
Record "Every logged step: player and all animals inside the 2 km reserve" ($bad -eq 0 -and $st.Count -gt 0) "$($st.Count) steps, $bad outside"
$sc = LogLines "$Out/route" 'Scattered'
Record "Vegetation: none outside the reserve" ($sc -match ' 0 outside') ($sc -join ' ')

# 5. Navigation marker follow, and the UI verification (keys, map clicks, resize); minimap and full-map screenshots
$c = Run "tracking" "$Out/tracking" @("--res", "1280", "720")
$v = LogLines "$Out/tracking" 'TRACKING VERDICT'
Record "Tracking marker follows a fleeing animal" ($v -match 'PASS') ($v -join ' ')
$c = Run "navverify" "$Out/navverify" @("--res", "1280", "720")
$nv = LogLines "$Out/navverify" 'NAVVERIFY'
$nvSum = $nv | Where-Object { $_ -match 'summary' }
$nvFail = @($nv | Where-Object { $_ -cmatch '^NAVVERIFY FAIL' }).Count
Record "Navigation UI verification (T, N, X, M, clicks, resize)" ($nvSum -match '0 failed' -and $nvFail -eq 0 -and $c -eq 0) ($nvSum -join ' ')
$nv | Set-Content "$Out/navverify_summary.txt"
$c = Run "navshots" "$Out/navshots" @("--res", "1280", "720")
$ns = @(Get-ChildItem "$Out/navshots" -Filter "n0*.png" -ErrorAction SilentlyContinue).Count
Record "Minimap, compass marker and full map screenshots" ($c -eq 0 -and $ns -ge 5) "$ns screenshots, exit $c"

# 6. Species reactions (deer, hare, fox), twice, identical
$sh = @()
foreach ($i in 1..2) { $c = Run "species" "$Out/species_run$i" @("--res", "1280", "720"); $sh += (Get-FileHash "$Out/species_run$i/species_state.log").Hash }
$sp = @(LogLines "$Out/species_run1" 'SPECIES')
Record "Species test x2 identical (deer, hare, fox)" (($sh | Select-Object -Unique).Count -eq 1 -and $sp.Count -eq 9) ("$($sp.Count) runs, " + $sh[0].Substring(0, 16))
$sp | Set-Content "$Out/species_summary.txt"
$c = Run "mammals" "$Out/mammals" @("--res", "1280", "720")
$ml = @(LogLines "$Out/mammals" 'BIRDS (RedDeerHind|MountainHare|Fox) ')
$mviol = @($ml | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|insideObstacle=[1-9]' }).Count
Record "Deer, hare, fox: no floating, burying, leaving the reserve or obstacle overlap" ($ml.Count -eq 9 -and $mviol -eq 0) "$($ml.Count) runs, $mviol with a violation"
$ml | Set-Content "$Out/mammals_summary.txt"

# 7. Heron, mallard flock, ptarmigan
$bh = @()
foreach ($i in 1..2) { $c = Run "birds" "$Out/birds_run$i" @("--res", "1280", "720"); $bh += (Get-FileHash "$Out/birds_run$i/birds_state.log").Hash }
$bl = @(LogLines "$Out/birds_run1" 'BIRDS (Heron|Mallard|Ptarmigan) ')
Record "Birds test x2 identical" (($bh | Select-Object -Unique).Count -eq 1 -and $bl.Count -eq 9) ("$($bl.Count) runs, " + $bh[0].Substring(0, 16))
$viol = @($bl | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|wadingTooDeep=[1-9]|duckOnLand=[1-9]|insideObstacle=[1-9]' }).Count
Record "Birds: no floating, burying, leaving the reserve, deep wading, duck on land, obstacle overlap" ($viol -eq 0) "$viol of $($bl.Count) runs with a violation"
$flock = @($bl | Where-Object { $_ -match 'Mallard\s+walk' -and $_ -match 'tookOff=6' -and $_ -match 'takeoffSpread=0\.[0-4]' })
Record "Mallard flock flushes together (walk approach: 6/6 within 0.5 s)" ($flock.Count -eq 1) (($bl | Where-Object { $_ -match 'Mallard\s+walk' }) -join ' ')
$bl | Set-Content "$Out/birds_summary.txt"

# 8. Whole-game flow, evidence shots, species load, audio, no crash
$c = Run "flow" "$Out/flow" @(); Record "UI flow (menu, field, pause, journal, summary, resize, restart)" ($c -eq 0 -and (Test-Path "$Out/flow/flow_summary.png")) "exit $c"
$c = Run "evidence" "$Out/evidence" @(); Record "Evidence shots incl. viewfinder, photographs and review in all three weathers" ($c -eq 0 -and (Test-Path "$Out/evidence/06_photo_review.png") -and (Test-Path "$Out/evidence/09_misty.png") -and (Test-Path "$Out/evidence/10_overcast_rain.png")) "exit $c"
$want = 'RedDeerStag', 'RedDeerHind', 'RedDeerCalf', 'Fox', 'MountainHare', 'Heron', 'Mallard', 'Ptarmigan'
$have = @(LogLines "$Out/evidence" ': head=\d+' | ForEach-Object { ($_ -split ':')[0] } | Select-Object -Unique)
Record "All species load (8: red deer stag, hind, calf, fox, mountain hare, heron, mallard, ptarmigan)" ((@($want | Where-Object { $have -contains $_ })).Count -eq $want.Count) ($have -join ', ')
$au = LogLines "$Out/evidence" 'Audio: playback device started'
$auFail = LogLines "$Out/evidence" 'Audio device unavailable'
Record "Audio device starts" ($au.Count -ge 1 -and $auFail.Count -eq 0) (($au + $auFail) -join ' ')
$d1 = (LogLines "$Out/evidence" 'CRASH')
Record "No crash entries in the log" ($d1.Count -eq 0) "$($d1.Count) crash lines"

# 9. All four graphics presets (Extra Low, Low, Medium, High) render the two standard views
$c = Run "qualitycompare" "$Out/qualitycompare" @("--res", "1280", "720")
$qs = @(Get-ChildItem "$Out/qualitycompare" -Filter "q_*.png" -ErrorAction SilentlyContinue).Count
Record "Graphics presets Extra Low, Low, Medium, High each render both views" ($c -eq 0 -and $qs -eq 8) "$qs screenshots, exit $c"

# 10. Photography acceptance (long): three native sizes, metadata incl. fixed-daylight lighting, cancel, tiled-versus-single seam test
if ($IncludePhotoTest) {
    $c = Run "phototest" "$Out/phototest" @("--res", "1280", "720")
    $pl = @(LogLines "$Out/phototest" 'PHOTOTEST size=')
    $ok = ($pl.Count -ge 4) -and (@($pl | Where-Object { $_ -match 'dimsOk=1 pngValid=1 metadataOk=1' -and $_ -match 'contentOk=1' }).Count -eq $pl.Count)
    Record "Photography: every size decodes at its dimensions with metadata (incl. fixed-daylight lighting) and content" $ok "$($pl.Count) photographs"
    $sizes = @($pl | ForEach-Object { [regex]::Match($_, 'decoded=(\d+x\d+)').Groups[1].Value } | Select-Object -Unique)
    Record "Photography: native sizes 1800x1200, 3000x2000 and 3840x2560 all present" ((@('1800x1200', '3000x2000', '3840x2560') | Where-Object { $sizes -contains $_ }).Count -eq 3) ($sizes -join ', ')
    $lt = @(LogLines "$Out/phototest" 'PHOTOTEST   meta Wildlens:Lighting')
    Record "Photography: metadata states the fixed daylight, no game clock" ($lt.Count -ge 3 -and (@($lt | Where-Object { $_ -notmatch 'Fixed daylight' }).Count -eq 0) -and @(LogLines "$Out/phototest" 'Wildlens:GameTime').Count -eq 0) ($lt | Select-Object -First 1)
    $cx = LogLines "$Out/phototest" 'PHOTOTEST cancel'
    Record "Photography: cancel works and the second begin is refused" ($cx -match 'secondBeginRefused=1' -and $cx -match 'cancelled=1' -and $cx -match 'resultReady=0') ($cx -join ' ')
    $sm = LogLines "$Out/phototest" 'PHOTOTEST seam'
    Record "Photography: tiled render matches a single render (no seam signature)" ($sm -match 'mean\|diff\|=[0-3]\.') ($sm -join ' ')
}

# 11. Relocated source scan (only meaningful after the slimming)
if ($CheckArchive) {
    $ar = & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\archive_source.ps1" -Verify 2>&1 | Out-String
    $ar | Set-Content "$Out/archive_verify.txt"
    Record "Relocated pine source scan: archive copy SHA-256 equals the recorded value" ($ar -match 'ARCHIVE OK') (($ar -split "`n" | Select-Object -Last 3) -join ' ')
}

# Restore the owner's log and prove it is the original
if (Test-Path backup_pre_sprint2\wildlens.log) { Copy-Item backup_pre_sprint2\wildlens.log wildlens.log -Force }
$lh = (Get-FileHash wildlens.log).Hash
Record "Owner's wildlens.log restored and unchanged" ($lh -eq 'A10487A74223152CC0A3A357EB2B1CC6258F332F8126D4AA115CFED5AA6924F8') $lh.Substring(0, 16)
$results | Format-Table -AutoSize | Out-String -Width 250 | Tee-Object "$Out/summary.txt"
$results | Export-Csv "$Out/summary.csv" -NoTypeInformation
"finished: $(Get-Date -Format s)" | Add-Content "$Out/run_info.txt"
if (@($results | Where-Object { $_.Result -eq 'FAIL' }).Count -eq 0) { Write-Host "ALL PASS"; exit 0 } else { Write-Host "SOME FAILED"; exit 1 }
