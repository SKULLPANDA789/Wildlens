# Runs one scripted scenario of a WILDLENS build and keeps the project's own wildlens.log intact.
#
# The game overwrites <project>\wildlens.log on every run. This script copies the run's log into the output folder and then restores the
# owner's log from backup_pre_sprint2\wildlens.log, so running scenarios never destroys it.
#
# Usage: powershell -File tools\run_overnight_scenario.ps1 -Scenario birds -Out evidence\overnight\birds\run1 [-Exe build_daylight_slim_gcc\wildlens.exe] [-Extra "--res 1280 720"]
param(
    [Parameter(Mandatory = $true)][string]$Scenario,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Exe = "build_daylight_slim_gcc\wildlens.exe",
    [string]$Extra = "--res 1280 720"
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
New-Item -ItemType Directory $Out -Force | Out-Null
$sw = [Diagnostics.Stopwatch]::StartNew()
$ErrorActionPreference = 'Continue'
$argList = @("--auto", $Scenario, "--out", $Out) + ($Extra -split ' ' | Where-Object { $_ })
& $Exe @argList 2>$null | Out-Null
$code = $LASTEXITCODE
$wall = [int]$sw.Elapsed.TotalSeconds
Copy-Item "$root\wildlens.log" "$Out\wildlens_run.log" -Force
if (Test-Path "$root\backup_pre_sprint2\wildlens.log") { Copy-Item "$root\backup_pre_sprint2\wildlens.log" "$root\wildlens.log" -Force }
"scenario=$Scenario exit=$code wall=${wall}s exe=$Exe" | Tee-Object -FilePath "$Out\run_summary.txt"
