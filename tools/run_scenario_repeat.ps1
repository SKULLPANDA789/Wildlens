# Runs one scripted scenario several times and checks that the per-step state logs are byte-identical.
#
#   powershell -File tools\run_scenario_repeat.ps1 -Scenario behaviour [-Runs 3] [-Exe D:\wl_build\sprint2\wildlens.exe] [-Out evidence/sprint2/s2-02]
#
# Scripted (--auto) runs ignore the physical keyboard and mouse, advance in fixed 1/30 s simulation steps and write
# <Out>/runN/<scenario>_state.log. Two runs with the same seed must produce the same file, whatever the frame rate.
param(
    [Parameter(Mandatory = $true)][string]$Scenario,
    [int]$Runs = 3,
    [string]$Exe = "D:\wl_build\sprint2\wildlens.exe",
    [string]$Out = "evidence/sprint2/repeat",
    [string[]]$ExtraArgs = @("--res", "1280", "720")
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$hashes = @()
for ($i = 1; $i -le $Runs; $i++) {
    $dir = "$Out/run$i"
    New-Item -ItemType Directory $dir -Force | Out-Null
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $ErrorActionPreference = 'Continue'   # the game logs to stderr; that is not an error
    & $Exe --auto $Scenario --out $dir @ExtraArgs 2>$null | Out-Null
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    $log = "$dir/${Scenario}_state.log"
    if ($code -ne 0 -or -not (Test-Path $log)) { Write-Host "run $i FAILED (exit $code)"; exit 1 }
    Copy-Item wildlens.log "$dir/wildlens_run.log"
    $h = (Get-FileHash $log -Algorithm SHA256).Hash
    $lines = (Get-Content $log | Measure-Object -Line).Lines
    $hashes += $h
    Write-Host ("run {0}: exit 0, {1,5:N1} s wall, {2} state lines, SHA-256 {3}" -f $i, $sw.Elapsed.TotalSeconds, $lines, $h.Substring(0, 16))
}
if (($hashes | Select-Object -Unique).Count -eq 1) { Write-Host "IDENTICAL: all $Runs state logs match byte for byte."; exit 0 }
else { Write-Host "DIFFERENT: the state logs do not match."; exit 2 }
