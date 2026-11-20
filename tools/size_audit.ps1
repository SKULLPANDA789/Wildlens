# Read-only size audit of the WILDLENS project folder (daylight/slimming task). Deletes and moves nothing.
# Measures every file (logical bytes, size on disk at the volume cluster size, SHA-256) and writes:
#   <Out>\files_<Tag>.csv          one row per file: path, bytes, ondisk, modified, sha256
#   <Out>\summary_<Tag>.csv        TOTAL, top-level and second-level folders: files, dirs, bytes, ondisk
#   <Out>\largest100_<Tag>.csv     the 100 largest files
#   <Out>\extensions_<Tag>.csv     totals per extension
#   <Out>\duplicates_<Tag>.csv     groups of byte-identical files (same SHA-256), every size
# Usage: powershell -File tools\size_audit.ps1 -Tag before [-Out evidence\daylight_slimming\inventory_before]
param([string]$Tag = "before", [string]$Out = "")
$root = Split-Path -Parent $PSScriptRoot
if (-not $Out) { $Out = "evidence\daylight_slimming\inventory_$Tag" }
Set-Location $root
$ErrorActionPreference = 'Continue'
$cluster = 4096
try { $cluster = [int](Get-CimInstance Win32_Volume -Filter "DriveLetter='$($root.Substring(0,2))'").BlockSize } catch {}
if ($cluster -le 0) { $cluster = 4096 }

$sha = [System.Security.Cryptography.SHA256]::Create()
function Hash-File($p) {
    try {
        $fs = [System.IO.File]::Open($p, 'Open', 'Read', 'ReadWrite')
        try { return ([BitConverter]::ToString($sha.ComputeHash($fs))).Replace('-', '') } finally { $fs.Dispose() }
    } catch { return 'UNREADABLE' }
}

# Enumerate BEFORE the output folder is created, so a "before" run measures the untouched project.
$all = Get-ChildItem -LiteralPath $root -Recurse -File -Force -ErrorAction SilentlyContinue
$dirs = Get-ChildItem -LiteralPath $root -Recurse -Directory -Force -ErrorAction SilentlyContinue
$rows = New-Object System.Collections.Generic.List[object]
foreach ($f in $all) {
    $rel = $f.FullName.Substring($root.Length + 1)
    $rows.Add([pscustomobject]@{
        Path = $rel; Bytes = [int64]$f.Length; OnDisk = [int64]([math]::Ceiling($f.Length / $cluster) * $cluster)
        Modified = $f.LastWriteTime.ToString('s'); Sha256 = (Hash-File $f.FullName)
    })
}
New-Item -ItemType Directory $Out -Force | Out-Null
$rows | Export-Csv "$Out\files_$Tag.csv" -NoTypeInformation

# Summary
$sum = New-Object System.Collections.Generic.List[object]
$tb = ($rows | Measure-Object Bytes -Sum).Sum; $td = ($rows | Measure-Object OnDisk -Sum).Sum
$sum.Add([pscustomobject]@{ Level = 'TOTAL'; Path = '.'; Files = $rows.Count; Dirs = @($dirs).Count; Bytes = $tb; OnDisk = $td; MB = [math]::Round($tb / 1MB, 1); GiB = [math]::Round($tb / 1GB, 3) })
$dirRel = @($dirs | ForEach-Object { $_.FullName.Substring($root.Length + 1) })
function Add-Level($level, $depth) {
    $groups = $rows | Where-Object { ($_.Path -split '\\').Count -gt $depth } | Group-Object { ($_.Path -split '\\')[0..($depth - 1)] -join '\' }
    foreach ($g in $groups) {
        $b = ($g.Group | Measure-Object Bytes -Sum).Sum; $o = ($g.Group | Measure-Object OnDisk -Sum).Sum
        $prefix = $g.Name + '\'
        $dc = @($dirRel | Where-Object { $_.StartsWith($prefix) }).Count
        $sum.Add([pscustomobject]@{ Level = $level; Path = $g.Name; Files = $g.Count; Dirs = $dc; Bytes = $b; OnDisk = $o; MB = [math]::Round($b / 1MB, 1); GiB = [math]::Round($b / 1GB, 3) })
    }
}
Add-Level 'TOP' 1
Add-Level 'SECOND' 2
# loose files in the root
foreach ($r in ($rows | Where-Object { ($_.Path -split '\\').Count -eq 1 })) {
    $sum.Add([pscustomobject]@{ Level = 'ROOTFILE'; Path = $r.Path; Files = 1; Dirs = 0; Bytes = $r.Bytes; OnDisk = $r.OnDisk; MB = [math]::Round($r.Bytes / 1MB, 3); GiB = [math]::Round($r.Bytes / 1GB, 4) })
}
$sum | Export-Csv "$Out\summary_$Tag.csv" -NoTypeInformation

$rows | Sort-Object Bytes -Descending | Select-Object -First 100 Path, Bytes, Sha256, Modified | Export-Csv "$Out\largest100_$Tag.csv" -NoTypeInformation
$rows | Group-Object { [IO.Path]::GetExtension($_.Path).ToLower() } | ForEach-Object {
    [pscustomobject]@{ Extension = $_.Name; Files = $_.Count; Bytes = ($_.Group | Measure-Object Bytes -Sum).Sum; MB = [math]::Round((($_.Group | Measure-Object Bytes -Sum).Sum) / 1MB, 2) }
} | Sort-Object Bytes -Descending | Export-Csv "$Out\extensions_$Tag.csv" -NoTypeInformation

$dupRows = foreach ($g in ($rows | Where-Object { $_.Bytes -gt 0 -and $_.Sha256 -ne 'UNREADABLE' } | Group-Object Sha256 | Where-Object { $_.Count -gt 1 })) {
    foreach ($m in $g.Group) { [pscustomobject]@{ Sha256 = $g.Name; Copies = $g.Count; Bytes = $m.Bytes; Path = $m.Path } }
}
$dupRows | Sort-Object Bytes -Descending | Export-Csv "$Out\duplicates_$Tag.csv" -NoTypeInformation

"audit [$Tag]: files=$($rows.Count) dirs=$(@($dirs).Count) bytes=$tb ($([math]::Round($tb/1MB,1)) MB) ondisk=$td cluster=$cluster -> $Out"
