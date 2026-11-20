# Read-only inventory of the WILDLENS project folder (Sprint 3 / P7). Deletes and moves nothing.
# Writes CSV files and a summary into the output folder; the Sprint 4 cleanup plan is written by hand from these.
#   powershell -File tools\inventory_project.ps1 [-Out evidence\overnight\final\inventory]
param([string]$Out = "evidence\overnight\final\inventory")
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
New-Item -ItemType Directory $Out -Force | Out-Null
$ErrorActionPreference = 'Continue'

# 1. Size per top-level entry (files and folders)
$rows = foreach ($e in Get-ChildItem -Force) {
    if ($e.PSIsContainer) {
        $files = Get-ChildItem $e.FullName -Recurse -File -Force -ErrorAction SilentlyContinue
        [pscustomobject]@{ Path = $e.Name; Kind = 'folder'; Files = @($files).Count; MB = [math]::Round((($files | Measure-Object Length -Sum).Sum) / 1MB, 1); Modified = $e.LastWriteTime.ToString('s') }
    } else {
        [pscustomobject]@{ Path = $e.Name; Kind = 'file'; Files = 1; MB = [math]::Round($e.Length / 1MB, 3); Modified = $e.LastWriteTime.ToString('s') }
    }
}
$rows | Sort-Object MB -Descending | Export-Csv "$Out\top_level_sizes.csv" -NoTypeInformation

# 2. Second level for the big folders
$big = foreach ($d in 'assets', 'assets_src', 'evidence', 'cache', 'third_party', 'photos', 'build', 'build_sprint2_gcc', 'build_tools', 'backup_pre_sprint2', 'backup_overnight_start') {
    if (Test-Path $d) {
        foreach ($e in Get-ChildItem $d -Force) {
            if ($e.PSIsContainer) {
                $files = Get-ChildItem $e.FullName -Recurse -File -Force -ErrorAction SilentlyContinue
                [pscustomobject]@{ Path = "$d\$($e.Name)"; Files = @($files).Count; MB = [math]::Round((($files | Measure-Object Length -Sum).Sum) / 1MB, 1) }
            } else { [pscustomobject]@{ Path = "$d\$($e.Name)"; Files = 1; MB = [math]::Round($e.Length / 1MB, 3) } }
        }
    }
}
$big | Sort-Object MB -Descending | Export-Csv "$Out\second_level_sizes.csv" -NoTypeInformation

# 3. Largest 60 files
Get-ChildItem -Recurse -File -Force -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notlike "*\$Out\*" } | Sort-Object Length -Descending | Select-Object -First 60 |
    ForEach-Object { [pscustomobject]@{ Path = $_.FullName.Substring($root.Length + 1); MB = [math]::Round($_.Length / 1MB, 2); Modified = $_.LastWriteTime.ToString('s') } } | Export-Csv "$Out\largest_files.csv" -NoTypeInformation

# 4. Duplicate files by SHA-256 (same size first), files of 64 KB or more, outside third_party and the output folder
$cand = Get-ChildItem -Recurse -File -Force -ErrorAction SilentlyContinue | Where-Object { $_.Length -ge 64KB -and $_.FullName -notlike "*\third_party\*" -and $_.FullName -notlike "*\$Out\*" }
$groups = $cand | Group-Object Length | Where-Object { $_.Count -gt 1 }
$dups = foreach ($g in $groups) {
    $hashed = $g.Group | ForEach-Object { [pscustomobject]@{ File = $_; Hash = (Get-FileHash $_.FullName -Algorithm SHA256).Hash } }
    foreach ($h in ($hashed | Group-Object Hash | Where-Object { $_.Count -gt 1 })) {
        foreach ($m in $h.Group) { [pscustomobject]@{ Hash = $h.Name.Substring(0, 16); MB = [math]::Round($m.File.Length / 1MB, 2); Copies = $h.Count; Path = $m.File.FullName.Substring($root.Length + 1) } }
    }
}
$dups | Sort-Object MB -Descending | Export-Csv "$Out\duplicates_by_hash.csv" -NoTypeInformation

# 5. File-type totals
Get-ChildItem -Recurse -File -Force -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notlike "*\$Out\*" } | Group-Object { $_.Extension.ToLower() } |
    ForEach-Object { [pscustomobject]@{ Extension = $_.Name; Files = $_.Count; MB = [math]::Round((($_.Group | Measure-Object Length -Sum).Sum) / 1MB, 1) } } | Sort-Object MB -Descending | Export-Csv "$Out\extension_totals.csv" -NoTypeInformation

"inventory written to $Out"
