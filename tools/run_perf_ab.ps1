# Same-session A/B performance runs of one build (Intel UHD / any GPU). Each variant is a set of WL_OPT_OFF switches; variants are
# interleaved (A B C D A B C D ...) so drift in this machine's GPU timing affects every variant equally.
#
#   powershell -File tools\run_perf_ab.ps1 -Out evidence/overnight/performance/ab1 -Variants "all-on=;lite-off=lite;tshadow-off=tshadow;both-off=lite,tshadow" `
#        [-Quality 0] [-Res "1920 1080"] [-Seconds 20] [-Rounds 2] [-Scale 0]
#
# A variant's text before '=' is its label, after '=' the WL_OPT_OFF value (empty = all optimisations on).
param(
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Variants = "all-on=;all-off=lite,tshadow",   # ';'-separated "label=switches" entries (powershell -File cannot pass an array)
    [int]$Quality = 0,
    [string]$Res = "1920 1080",
    [int]$Seconds = 20,
    [int]$Rounds = 2,
    [double]$Scale = 0,
    [string]$Exe = "D:\wl_build\sprint3\wildlens_perf.exe",
    [string]$Extra = ""
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ErrorActionPreference = 'Continue'
$rows = @()
$resArgs = $Res -split ' '
for ($r = 1; $r -le $Rounds; $r++) {
    foreach ($v in ($Variants -split ';')) {
        $label, $rest = $v -split '=', 2
        $off, $varExtra = ($rest + '|') -split '\|', 3     # "label=switches|extra command-line arguments"
        $dir = "$Out/$label-r$r"
        New-Item -ItemType Directory $dir -Force | Out-Null
        if ($off) { $env:WL_OPT_OFF = $off } else { Remove-Item Env:\WL_OPT_OFF -ErrorAction SilentlyContinue }
        $args2 = @("--perf", "$Seconds", "--quality", "$Quality", "--res") + $resArgs + @("--out", $dir)
        if ($Scale -gt 0) { $args2 += @("--render-scale", "$Scale") }
        if ($Extra) { $args2 += ($Extra -split ' ') }
        if ($varExtra) { $args2 += ($varExtra -split ' ' | Where-Object { $_ }) }
        & $Exe @args2 2>$null | Out-Null
        Remove-Item Env:\WL_OPT_OFF -ErrorAction SilentlyContinue
        $f = Get-ChildItem $dir -Filter "perf_*.txt" | Select-Object -First 1
        if ($f) {
            $t = Get-Content $f.FullName -Raw
            $frame = [regex]::Match($t, 'frame ms mean ([\d.]+) \(([\d.]+) fps\) p50 ([\d.]+) p95 ([\d.]+)')
            $gpu = [regex]::Match($t, 'gpu ms \(timer query\) p50 ([\d.]+) p95 ([\d.]+)')
            $med = [regex]::Match($t, 'median passes ms: shadow ([\d.]+) reflection ([\d.]+) prepass ([\d.]+) ssao ([\d.]+) opaque ([\d.]+) water ([\d.]+) post ([\d.]+)')
            $internal = [regex]::Match($t, 'internal (\d+x\d+)')
            $rows += [pscustomobject]@{ Round = $r; Variant = $label; Internal = $internal.Groups[1].Value; FrameMeanMs = [double]$frame.Groups[1].Value; Fps = [double]$frame.Groups[2].Value; FrameP50 = [double]$frame.Groups[3].Value; FrameP95 = [double]$frame.Groups[4].Value; GpuP50 = [double]$gpu.Groups[1].Value
                Shadow = [double]$med.Groups[1].Value; Prepass = [double]$med.Groups[3].Value; Opaque = [double]$med.Groups[5].Value; Water = [double]$med.Groups[6].Value; Post = [double]$med.Groups[7].Value }
        } else { $rows += [pscustomobject]@{ Round = $r; Variant = $label; Internal = "no result" } }
    }
}
$rows | Export-Csv "$Out/ab_results.csv" -NoTypeInformation
$rows | Format-Table -AutoSize | Out-String | Tee-Object "$Out/ab_results.txt"
if (Test-Path backup_pre_sprint2\wildlens.log) { Copy-Item backup_pre_sprint2\wildlens.log wildlens.log -Force }
"summary by variant (median over rounds):"
$rows | Group-Object Variant | ForEach-Object { $g = $_.Group; [pscustomobject]@{ Variant = $_.Name; Rounds = $g.Count; GpuP50Ms = ($g.GpuP50 | Sort-Object)[[int](($g.Count - 1) / 2)]; FrameMeanMs = ($g.FrameMeanMs | Sort-Object)[[int](($g.Count - 1) / 2)]; Fps = ($g.Fps | Sort-Object)[[int](($g.Count - 1) / 2)] } } | Format-Table -AutoSize | Out-String | Tee-Object "$Out/ab_summary.txt"
