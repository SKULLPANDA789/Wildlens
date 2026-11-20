# Same-session performance comparison of two builds (for example the Sprint 3 build in golden-evening light and the fixed-daylight build)
# on the scripted 20 s walk toward the loch, at every graphics preset. Runs are interleaved (A B A B ...) because this machine's GPU timing
# drifts by about +-30 % between runs; only same-session comparisons mean anything. Real time, real frame rate: the number printed is the
# measured frame time, not an estimate.
#
#   powershell -File tools\run_perf_compare.ps1 -Out evidence/daylight_slimming/performance -ExeA build_sprint3_gcc\wildlens.exe -ExeB build_daylight_slim_gcc\wildlens.exe
#                                               [-Res "1920 1080"] [-Seconds 20] [-Rounds 2] [-Presets "extralow,low,medium,high"]
param(
    [Parameter(Mandatory = $true)][string]$Out,
    [Parameter(Mandatory = $true)][string]$ExeA,
    [Parameter(Mandatory = $true)][string]$ExeB,
    [string]$LabelA = "A (before)",
    [string]$LabelB = "B (after)",
    [string]$Res = "1920 1080",
    [int]$Seconds = 20,
    [int]$Rounds = 2,
    [string]$Presets = "extralow,low,medium,high"
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ErrorActionPreference = 'Continue'
$resArgs = $Res -split ' '
$rows = @()
for ($r = 1; $r -le $Rounds; $r++) {
    foreach ($p in ($Presets -split ',')) {
        foreach ($b in @(@{ L = $LabelA; E = $ExeA; K = 'A' }, @{ L = $LabelB; E = $ExeB; K = 'B' })) {
            $dir = "$Out/$p-$($b.K)-r$r"
            New-Item -ItemType Directory $dir -Force | Out-Null
            $q = switch ($p) { 'extralow' { 0 } 'low' { 0 } 'medium' { 1 } default { 2 } }
            $args2 = @("--perf", "$Seconds", "--quality", "$q", "--res") + $resArgs + @("--out", $dir)
            if ($p -eq 'extralow') { $args2 += "--extra-low" }
            & $b.E @args2 2>$null | Out-Null
            $f = Get-ChildItem $dir -Filter "perf_*.txt" | Select-Object -First 1
            if ($f) {
                $t = Get-Content $f.FullName -Raw
                $frame = [regex]::Match($t, 'frame ms mean ([\d.]+) \(([\d.]+) fps\) p50 ([\d.]+) p95 ([\d.]+)')
                $gpu = [regex]::Match($t, 'gpu ms \(timer query\) p50 ([\d.]+) p95 ([\d.]+)')
                $cpu = [regex]::Match($t, 'cpu ms p50 ([\d.]+) p95 ([\d.]+)')
                $internal = [regex]::Match($t, 'internal (\d+x\d+)')
                $med = [regex]::Match($t, 'median passes ms: shadow ([\d.]+) reflection ([\d.]+) prepass ([\d.]+) ssao ([\d.]+) opaque ([\d.]+) water ([\d.]+) post ([\d.]+)')
                $rows += [pscustomobject]@{ Round = $r; Preset = $p; Build = $b.L; Internal = $internal.Groups[1].Value; Fps = [double]$frame.Groups[2].Value; FrameMeanMs = [double]$frame.Groups[1].Value
                    FrameP50 = [double]$frame.Groups[3].Value; FrameP95 = [double]$frame.Groups[4].Value; CpuP50 = [double]$cpu.Groups[1].Value; GpuP50 = [double]$gpu.Groups[1].Value
                    Shadow = [double]$med.Groups[1].Value; Opaque = [double]$med.Groups[5].Value }
            } else { $rows += [pscustomobject]@{ Round = $r; Preset = $p; Build = $b.L; Internal = "no result" } }
        }
    }
}
$rows | Export-Csv "$Out/perf_results.csv" -NoTypeInformation
$rows | Format-Table -AutoSize | Out-String -Width 220 | Tee-Object "$Out/perf_results.txt"
"mean over rounds (every column is the mean of the same runs; the range of the per-run frame rate is shown because this machine drifts):"
$sum = $rows | Where-Object { $_.Internal -ne 'no result' } | Group-Object Preset, Build | ForEach-Object {
    $g = $_.Group
    $mean = { param($prop) [math]::Round((($g | ForEach-Object { [double]$_.$prop }) | Measure-Object -Average).Average, 2) }
    $fpsAll = @($g | ForEach-Object { [double]$_.Fps })
    $meanMs = & $mean 'FrameMeanMs'
    [pscustomobject]@{ Preset = $g[0].Preset; Build = $g[0].Build; Internal = $g[0].Internal; Runs = $g.Count
        FpsFromMeanMs = [math]::Round(1000 / $meanMs, 1); FpsRunMin = ($fpsAll | Measure-Object -Minimum).Minimum; FpsRunMax = ($fpsAll | Measure-Object -Maximum).Maximum
        FrameMeanMs = $meanMs; FrameP95Ms = & $mean 'FrameP95'; CpuP50Ms = & $mean 'CpuP50'; GpuP50Ms = & $mean 'GpuP50'; ShadowMs = & $mean 'Shadow'; OpaqueMs = & $mean 'Opaque' }
}
$sum | Format-Table -AutoSize | Out-String -Width 220 | Tee-Object "$Out/perf_summary.txt"
$sum | Export-Csv "$Out/perf_summary.csv" -NoTypeInformation
if (Test-Path backup_pre_sprint2\wildlens.log) { Copy-Item backup_pre_sprint2\wildlens.log wildlens.log -Force }
