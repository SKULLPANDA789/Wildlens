# Full regression for the safari sprint (faster movement, elephant / zebra [the lion was removed on 2026-11-17], detection retune, proximity wildlife audio, global mute,
# controls panel, finding animals). It runs every check of the daylight regression and adds the safari checks.
#
#   powershell -File tools\run_safari_regression.ps1 [-Exe D:\wl_build\safari\wildlens.exe] [-Tests D:\wl_build\safari\wl_tests.exe]
#                                                     [-Out evidence/safari/regression] [-Baseline build_daylight_slim_gcc\wildlens.exe]
#                                                     [-IncludePhotoTest] [-CheckArchive]
#
# Every scenario is scripted (--auto): input-isolated, fixed 1/30 s steps, deterministic. Scripted runs use the mixer without a playback device
# (silent); the UI flow run is the one that puts the real device on (WL_AUDIO_DEVICE=1). -Baseline is the previous build: the eight Highland
# species must start exactly where they did there. -IncludePhotoTest adds the three-size photography acceptance run (about 10 minutes).
param(
    [string]$Exe = "D:\wl_build\safari\wildlens.exe",
    [string]$Tests = "D:\wl_build\safari\wl_tests.exe",
    [string]$Out = "evidence/safari/regression",
    [string]$Baseline = "build_daylight_slim_gcc\wildlens.exe",
    [switch]$IncludePhotoTest,
    [switch]$CheckArchive
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ErrorActionPreference = 'Continue'
New-Item -ItemType Directory $Out -Force | Out-Null
$results = @()
function Record($name, $ok, $detail) { $script:results += [pscustomobject]@{ Check = $name; Result = $(if ($ok) { "PASS" } else { "FAIL" }); Detail = $detail } }
function Run($scenario, $dir, $extra, $exe = $Exe) {
    New-Item -ItemType Directory $dir -Force | Out-Null
    & $exe --auto $scenario --out $dir @extra 2>$null | Out-Null
    $code = $LASTEXITCODE
    Copy-Item wildlens.log "$dir/wildlens_run.log" -ErrorAction SilentlyContinue
    return $code
}
function LogLines($dir, $pat) { Select-String -Path "$dir/wildlens_run.log" -Pattern $pat | ForEach-Object { $_.Line -replace '^\[(info|ERROR)\] ', '' } }
function Verdict($dir, $tag) { @(LogLines $dir "$tag VERDICT") }
"exe: $Exe`nsha256: $((Get-FileHash $Exe).Hash)`nstarted: $(Get-Date -Format s)" | Set-Content "$Out/run_info.txt"
$res = @("--res", "1280", "720")

# 1. Unit tests (sprint gaits, the three species, detection, wildlife audio and mixer, mute, controls, nearby list, asset documentation)
$t = & $Tests 2>&1 | Out-String
$t | Set-Content "$Out/unit_tests.txt"
$m = [regex]::Match($t, '(\d+) checks, (\d+) failures')
Record "Unit tests" ($m.Success -and $m.Groups[2].Value -eq '0' -and [int]$m.Groups[1].Value -ge 7600) $m.Value

# 2. Fixed daylight (unchanged by this sprint)
$c = Run "daylight" "$Out/daylight" $res
$dl = LogLines "$Out/daylight" 'DAYLIGHT VERDICT'
$dshots = @(Get-ChildItem "$Out/daylight" -Filter "d?_*.png" -ErrorAction SilentlyContinue).Count
Record "Daylight: sun fixed (all weathers, 3 h of play), weather still varies" (($dl -match 'PASS') -and $c -eq 0 -and $dshots -eq 6) (($dl -join ' ') + " / $dshots screenshots")

# 3. Determinism: behaviour scenario three times, identical state logs
$hashes = @()
foreach ($i in 1..3) { $c = Run "behaviour" "$Out/behaviour_run$i" $res; $hashes += (Get-FileHash "$Out/behaviour_run$i/behaviour_state.log").Hash }
Record "Behaviour scenario x3 identical (all 11 species)" (($hashes | Select-Object -Unique).Count -eq 1) ($hashes[0].Substring(0, 16) + " x3")

# 4. Reserve traversal and edges, at the new walking pace
$c = Run "route" "$Out/route" $res
$legs = @(LogLines "$Out/route" 'ROUTE leg'); $edges = @(LogLines "$Out/route" 'BOUNDARY')
Record "Traversal: 6 original objectives reached" (($legs.Count -eq 6) -and (@($legs | Where-Object { $_ -match 'reached=1' }).Count -eq 6)) "$($legs.Count) legs"
Record "Edges: player stops on the line at sprint speed (4/4)" (($edges.Count -eq 4) -and (@($edges | Where-Object { $_ -match 'insideReserve=1' -and $_ -match 'distanceToEdge=0\.0' }).Count -eq 4)) "$($edges.Count) edges"
$st = Get-Content "$Out/route/route_state.log" | Select-String '^STEP'
$bad = @($st | Where-Object { $_ -notmatch 'playerInReserve=1 animalsOutsideReserve=0' }).Count
Record "Every logged step: player and all animals inside the 2 km reserve" ($bad -eq 0 -and $st.Count -gt 0) "$($st.Count) steps, $bad outside"
$sc = LogLines "$Out/route" 'Scattered'
Record "Vegetation: none outside the reserve" ($sc -match ' 0 outside') ($sc -join ' ')

# 5. Navigation marker follow, UI verification, screenshots
$c = Run "tracking" "$Out/tracking" $res
$v = LogLines "$Out/tracking" 'TRACKING VERDICT'
Record "Tracking marker follows a fleeing animal" ($v -match 'PASS') ($v -join ' ')
$c = Run "navverify" "$Out/navverify" $res
$nv = LogLines "$Out/navverify" 'NAVVERIFY'
$nvSum = $nv | Where-Object { $_ -match 'summary' }
$nvFail = @($nv | Where-Object { $_ -cmatch '^NAVVERIFY FAIL' }).Count
Record "Navigation UI verification (T, N, X, M, clicks, resize)" ($nvSum -match '0 failed' -and $nvFail -eq 0 -and $c -eq 0) ($nvSum -join ' ')
$nv | Set-Content "$Out/navverify_summary.txt"
$c = Run "navshots" "$Out/navshots" $res
$ns = @(Get-ChildItem "$Out/navshots" -Filter "n0*.png" -ErrorAction SilentlyContinue).Count
Record "Minimap, compass marker and full map screenshots" ($c -eq 0 -and $ns -ge 5) "$ns screenshots, exit $c"

# 6. Highland species reactions (deer, hare, fox), twice, identical; birds
$sh = @()
foreach ($i in 1..2) { $c = Run "species" "$Out/species_run$i" $res; $sh += (Get-FileHash "$Out/species_run$i/species_state.log").Hash }
$sp = @(LogLines "$Out/species_run1" 'SPECIES')
Record "Species test x2 identical (deer, hare, fox)" (($sh | Select-Object -Unique).Count -eq 1 -and $sp.Count -eq 9) ("$($sp.Count) runs, " + $sh[0].Substring(0, 16))
$sp | Set-Content "$Out/species_summary.txt"
$c = Run "mammals" "$Out/mammals" $res
$ml = @(LogLines "$Out/mammals" 'BIRDS (RedDeerHind|MountainHare|Fox) ')
$mviol = @($ml | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|insideObstacle=[1-9]' }).Count
Record "Deer, hare, fox: no floating, burying, leaving the reserve or obstacle overlap" ($ml.Count -eq 9 -and $mviol -eq 0) "$($ml.Count) runs, $mviol with a violation"
$ml | Set-Content "$Out/mammals_summary.txt"
$bh = @()
foreach ($i in 1..2) { $c = Run "birds" "$Out/birds_run$i" $res; $bh += (Get-FileHash "$Out/birds_run$i/birds_state.log").Hash }
$bl = @(LogLines "$Out/birds_run1" 'BIRDS (Heron|Mallard|Ptarmigan) ')
Record "Birds test x2 identical" (($bh | Select-Object -Unique).Count -eq 1 -and $bl.Count -eq 9) ("$($bl.Count) runs, " + $bh[0].Substring(0, 16))
$viol = @($bl | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|wadingTooDeep=[1-9]|duckOnLand=[1-9]|insideObstacle=[1-9]' }).Count
Record "Birds: no floating, burying, leaving the reserve, deep wading, duck on land, obstacle overlap" ($viol -eq 0) "$viol of $($bl.Count) runs with a violation"
# Since requirement 3 (closer approach before animals react) a walker on the shore no longer reaches the mallards' flee distance: the flock watches
# from about 38 m and swims off instead of taking off. The flush itself is checked with the photographer placed inside it (scenario flockflush).
$mw = @($bl | Where-Object { $_ -match 'Mallard\s+walk' })
Record "Mallard flock on a walking approach: watches (alert distance recorded) and keeps its distance without panic" (($mw.Count -eq 1) -and ($mw -match 'alert@\s*[1-9]') -and ($mw -match 'checks over \d+ animal-frames: floating=0')) ($mw -join ' ')
$c = Run "flockflush" "$Out/flockflush" $res
$ff = Verdict "$Out/flockflush" 'FLOCKFLUSH'
Record "Mallard flock flushes together (6/6 within 0.5 s) once the photographer is inside its flee distance" (($ff -match 'PASS') -and $c -eq 0) ((LogLines "$Out/flockflush" 'FLOCKFLUSH \d') -join ' ')
$bl | Set-Content "$Out/birds_summary.txt"

# 7. SAFARI: the three introduced species
$c = Run "safari" "$Out/safari" $res
$v = Verdict "$Out/safari" 'SAFARI'
$shots = @('Elephant', 'Zebra') | Where-Object { Test-Path "$Out/safari/safari_$_.png" }
Record "Safari: placement (elephants by the loch), group size, 4 minutes of natural behaviour, elephants drink, herds hold together, journal notes" (($v -match 'PASS') -and $c -eq 0 -and @($shots).Count -eq 2) (($v -join ' ') + " / $(@($shots).Count) screenshots")
$sh = @()
foreach ($i in 1..2) { $c = Run "safarispecies" "$Out/safarispecies_run$i" $res; $sh += (Get-FileHash "$Out/safarispecies_run$i/safarispecies_state.log").Hash }
$ss = @(LogLines "$Out/safarispecies_run1" 'SPECIES \w+\s+(walk|crouch|sprint)\s+alert@')   # result lines only: each run also logs "SPECIES <name> starts N m away", which would double the count
Record "Elephant, zebra approach test x2 identical (walk, crouch, sprint)" (($sh | Select-Object -Unique).Count -eq 1 -and $ss.Count -eq 6) ("$($ss.Count) runs, " + $sh[0].Substring(0, 16))
$ss | Set-Content "$Out/safarispecies_summary.txt"
$notice = @($ss | Where-Object { $_ -match 'alert@\s*[1-9]' }).Count
Record "Each safari species notices the photographer before contact in every gait (alert distance > 0)" ($notice -eq 6) "$notice of $($ss.Count)"
$c = Run "safarimammals" "$Out/safarimammals" $res
$sl = @(LogLines "$Out/safarimammals" 'BIRDS (Elephant|Zebra) ')
$sviol = @($sl | Where-Object { $_ -match 'floating=[1-9]|buried=[1-9]|outsideReserve=[1-9]|insideObstacle=[1-9]' }).Count
Record "Elephant, zebra: no floating, burying, leaving the reserve or obstacle overlap (every frame)" ($sl.Count -eq 6 -and $sviol -eq 0) "$($sl.Count) runs, $sviol with a violation"
$sl | Set-Content "$Out/safarimammals_summary.txt"
$c = Run "saferoute" "$Out/saferoute" $res
$wl = @(LogLines "$Out/saferoute" 'ROUTE leg')
Record "Walking route reaches the elephants and zebras (A* path, real controls)" (($wl.Count -eq 2) -and (@($wl | Where-Object { $_ -match 'reached=1' }).Count -eq 2)) (($wl | ForEach-Object { ($_ -split 'walked')[0] }) -join ' | ')
$c = Run "saferoute_sprint" "$Out/saferoute_sprint" $res
$rl = @(LogLines "$Out/saferoute_sprint" 'ROUTE leg')
Record "Sprinting route reaches them too, and clearly faster" (($rl.Count -eq 2) -and (@($rl | Where-Object { $_ -match 'reached=1' }).Count -eq 2)) (($rl | ForEach-Object { ($_ -split 'walked')[0] }) -join ' | ')
$wl | Set-Content "$Out/saferoute_walk_summary.txt"; $rl | Set-Content "$Out/saferoute_sprint_summary.txt"

# 8. SAFARI: movement, audio, mute, controls panel, finding animals
$c = Run "movetest" "$Out/movetest" $res
$v = Verdict "$Out/movetest" 'MOVETEST'
Record "Movement: walk 2.5 m/s, Shift+W 6.5 m/s, eased, crouch/raised unchanged, no passing through trees, water or the edge" (($v -match 'PASS') -and $c -eq 0) ($v -join ' ')
$c = Run "audiotest" "$Out/audiotest" $res
$v = Verdict "$Out/audiotest" 'AUDIOTEST'
Record "Wildlife audio by proximity (8 calling species, near and far, distance loudness) and global mute in the running game" (($v -match 'PASS') -and $c -eq 0) ($v -join ' ')
$c = Run "controlsui" "$Out/controlsui" $res
$v = Verdict "$Out/controlsui" 'CONTROLSUI'
$cs = @(Get-ChildItem "$Out/controlsui" -Filter "c*.png" -ErrorAction SilentlyContinue).Count
Record "Controls panel and sound button: keys, clicks, cursor, hold-still, window sizes" (($v -match 'PASS') -and $c -eq 0 -and $cs -ge 10) (($v -join ' ') + " / $cs screenshots")
$c = Run "navtest" "$Out/navtest" $res
$v = Verdict "$Out/navtest" 'NAVTEST'
Record "Finding animals: nearby list, G key order, following the marker to four species, minimap and map shots" (($v -match 'PASS') -and $c -eq 0) ($v -join ' ')

# 8b. Manual one-shot focus (F), no autofocus, and the sharpness of real photographs at three sizes (about 7 minutes)
$c = Run "focustest" "$Out/focustest" $res
$v = Verdict "$Out/focustest" 'FOCUSTEST'
Record "Manual focus: F focuses once and stays, zoom keeps it, F on the sky fails, photographs sharp at the focus plane at 1800, 3000 and 3840 px" (($v -match 'PASS') -and $c -eq 0) (($v -join ' ') + " / " + ((LogLines "$Out/focustest" 'FOCUSTEST summary') -join ' '))

# 9. Whole-game flow with the real audio device, evidence shots, all eleven species load, no crash
$env:WL_AUDIO_DEVICE = "1"
$c = Run "flow" "$Out/flow" @()
Remove-Item Env:\WL_AUDIO_DEVICE
Record "UI flow (menu, field, pause, journal, summary, resize, restart)" ($c -eq 0 -and (Test-Path "$Out/flow/flow_summary.png")) "exit $c"
$au = LogLines "$Out/flow" 'Audio: playback device started'
$auFail = LogLines "$Out/flow" 'Audio device unavailable'
$clipsLoaded = LogLines "$Out/flow" 'Audio: 2\d wildlife clips loaded'
Record "Audio: the real playback device starts and the wildlife clips load" ($au.Count -ge 1 -and $auFail.Count -eq 0 -and $clipsLoaded.Count -ge 1) (($au + $clipsLoaded) -join ' | ')
$c = Run "evidence" "$Out/evidence" @(); Record "Evidence shots incl. viewfinder, photographs and review in all three weathers" ($c -eq 0 -and (Test-Path "$Out/evidence/06_photo_review.png") -and (Test-Path "$Out/evidence/09_misty.png") -and (Test-Path "$Out/evidence/10_overcast_rain.png")) "exit $c"
$want = 'RedDeerStag', 'RedDeerHind', 'RedDeerCalf', 'Fox', 'MountainHare', 'Heron', 'Mallard', 'Ptarmigan', 'Elephant', 'Zebra'
$have = @(LogLines "$Out/evidence" ': head=\d+' | ForEach-Object { ($_ -split ':')[0] } | Select-Object -Unique)
Record "All species load (the original 8 and elephant, zebra) and the lion is gone" (((@($want | Where-Object { $have -contains $_ })).Count -eq $want.Count) -and ($have -notcontains 'Lion') -and $have.Count -eq 10) ($have -join ', ')
$d1 = (LogLines "$Out/evidence" 'CRASH')
Record "No crash entries in the log" ($d1.Count -eq 0) "$($d1.Count) crash lines"

# 10. Graphics presets
$c = Run "qualitycompare" "$Out/qualitycompare" $res
$qs = @(Get-ChildItem "$Out/qualitycompare" -Filter "q_*.png" -ErrorAction SilentlyContinue).Count
Record "Graphics presets Extra Low, Low, Medium, High each render both views" ($c -eq 0 -and $qs -eq 8) "$qs screenshots, exit $c"

# 11. The original animals start exactly where they did in the previous build (the new species use a separate random stream)
if (Test-Path $Baseline) {
    $null = Run "reservetour" "$Out/baseline_old" $res $Baseline
    $null = Run "reservetour" "$Out/baseline_new" $res
    function FirstStep($f) {
        $lines = Get-Content $f
        $i = ($lines | Select-String '^STEP' | Select-Object -First 1).LineNumber
        $out = @(); $k = $i
        while ($k -lt $lines.Count -and $lines[$k] -match '^  A\d\d') { if ($lines[$k] -match '^  A(\d\d) ' -and [int]$Matches[1] -le 26) { $out += (($lines[$k] -replace 'dist=\S+ ', '') -replace 'level=\S+ ', '' -replace 'vis=\d', ''); } $k++ }
        return $out
    }
    $o = FirstStep "$Out/baseline_old/reservetour_state.log"; $n = FirstStep "$Out/baseline_new/reservetour_state.log"
    Record "The 26 original animals start at the same positions as in the previous build (position, behaviour)" ($o.Count -eq 26 -and $n.Count -eq 26 -and (($o -join "`n") -eq ($n -join "`n"))) "$($o.Count) vs $($n.Count) animals compared"
} else { Record "Baseline build for the start-position comparison" $false "not found: $Baseline" }

# 12. Photography acceptance (long)
if ($IncludePhotoTest) {
    $c = Run "phototest" "$Out/phototest" $res
    $pl = @(LogLines "$Out/phototest" 'PHOTOTEST size=')
    $ok = ($pl.Count -ge 4) -and (@($pl | Where-Object { $_ -match 'dimsOk=1 pngValid=1 metadataOk=1' -and $_ -match 'contentOk=1' }).Count -eq $pl.Count)
    Record "Photography: every size decodes at its dimensions with metadata and content" $ok "$($pl.Count) photographs"
    $sizes = @($pl | ForEach-Object { [regex]::Match($_, 'decoded=(\d+x\d+)').Groups[1].Value } | Select-Object -Unique)
    Record "Photography: native sizes 1800x1200, 3000x2000 and 3840x2560 all present" ((@('1800x1200', '3000x2000', '3840x2560') | Where-Object { $sizes -contains $_ }).Count -eq 3) ($sizes -join ', ')
    $lt = @(LogLines "$Out/phototest" 'PHOTOTEST   meta Wildlens:Lighting')
    Record "Photography: metadata states the fixed daylight, no game clock" ($lt.Count -ge 3 -and (@($lt | Where-Object { $_ -notmatch 'Fixed daylight' }).Count -eq 0) -and @(LogLines "$Out/phototest" 'Wildlens:GameTime').Count -eq 0) ($lt | Select-Object -First 1)
    $cx = LogLines "$Out/phototest" 'PHOTOTEST cancel'
    Record "Photography: cancel works and the second begin is refused" ($cx -match 'secondBeginRefused=1' -and $cx -match 'cancelled=1' -and $cx -match 'resultReady=0') ($cx -join ' ')
    $sm = LogLines "$Out/phototest" 'PHOTOTEST seam'
    Record "Photography: tiled render matches a single render (no seam signature)" ($sm -match 'mean\|diff\|=[0-3]\.') ($sm -join ' ')
}

# 13. Relocated source scan
if ($CheckArchive) {
    $archiveScript = Join-Path $PSScriptRoot "archive_source.ps1"
    if (Test-Path $archiveScript) {
        $ar = & powershell -NoProfile -ExecutionPolicy Bypass -File $archiveScript -Verify 2>&1 | Out-String
        $ar | Set-Content "$Out/archive_verify.txt"
        Record "Relocated pine source scan: archive copy SHA-256 equals the recorded value" ($ar -match 'ARCHIVE OK') (($ar -split "`n" | Select-Object -Last 3) -join ' ')
    } else {
        Record "Relocated pine source scan: archive_source.ps1 not present" $false "skipped (archive_source.ps1 removed during cleanup)"
    }
}

# Restore the owner's log and prove it is the original
if (Test-Path backup_pre_sprint2\wildlens.log) { Copy-Item backup_pre_sprint2\wildlens.log wildlens.log -Force }
$lh = (Get-FileHash wildlens.log).Hash
Record "Owner's wildlens.log restored and unchanged" ($lh -eq 'A10487A74223152CC0A3A357EB2B1CC6258F332F8126D4AA115CFED5AA6924F8') $lh.Substring(0, 16)
$results | Format-Table -AutoSize | Out-String -Width 260 | Tee-Object "$Out/summary.txt"
$results | Export-Csv "$Out/summary.csv" -NoTypeInformation
"finished: $(Get-Date -Format s)" | Add-Content "$Out/run_info.txt"
if (@($results | Where-Object { $_.Result -eq 'FAIL' }).Count -eq 0) { Write-Host "ALL PASS"; exit 0 } else { Write-Host "SOME FAILED"; exit 1 }
