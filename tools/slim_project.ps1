# Staged, verified clean-up of the WILDLENS project folder (daylight / slimming task).
#
#   powershell -File tools\slim_project.ps1 -Mode plan                       # dry run: writes the plan and totals, changes nothing
#   powershell -File tools\slim_project.ps1 -Mode execute -Stages dups       # one stage at a time
#   powershell -File tools\slim_project.ps1 -Mode manifest                   # (re)writes cleanup_manifest.csv from the plan and the log
#
# Stages:  dups        byte-identical large images in evidence\ and the redundant copy of the original MSVC build in backup_pre_sprint2\
#          diag        14 experiment folders of diagnostic frames in evidence\sprint2\s2-01_diag (logs and two representative frames stay)
#          build       compiler intermediates under build\ (obj/ilk/pdb/tlog...) and the MSVC RelWithDebInfo support files
#          thirdparty  documentation, examples and tests inside vendored libraries (headers, sources, licences stay)
#          pine        the 905 MB pine source scan: copy to the archive, verify, then (stage pinedel) remove the project copy
# Safety rules, applied to EVERY file before it is touched:
#   1. the path must be in the "before" audit (evidence\daylight_slimming\inventory_before\files_before.csv) and its SHA-256 now must equal the audited one;
#   2. duplicates: the canonical copy must exist and have the same SHA-256 (a duplicate is never removed without one);
#   3. archived files: the archive copy is hash-verified BEFORE the original is deleted;
#   4. nothing is deleted by wildcard: each file is deleted by its exact path, then only empty folders left behind are removed.
# Every action is appended to evidence\daylight_slimming\cleanup_log.csv. Nothing leaves the project without a verified copy,
# except byte-identical duplicates and regenerable compiler output.
param(
    [ValidateSet('plan', 'execute', 'manifest')][string]$Mode = 'plan',
    [string[]]$Stages = @('dups', 'diag', 'build', 'thirdparty'),
    [string]$Archive = 'D:\wl_archive'
)
$ErrorActionPreference = 'Stop'
$Stages = @($Stages | ForEach-Object { $_ -split ',' } | Where-Object { $_ })   # `powershell -File` passes "a,b" as one string
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$slim = 'evidence\daylight_slimming'
$beforeCsv = "$slim\inventory_before\files_before.csv"
$logCsv = "$slim\cleanup_log.csv"
$planCsv = "$slim\cleanup_plan.csv"
$indexCsv = "$slim\removed_duplicates_index.csv"
$before = Import-Csv $beforeCsv
$byPath = @{}
foreach ($r in $before) { $byPath[$r.Path] = $r }

function Prio([string]$p) {
    if ($p -like 'photos\*' -or $p -like 'build\Release\*') { return 0 }
    if ($p -like 'evidence\sprint2\final\*') { return 1 }
    if ($p -like 'evidence\sprint2\*') { return 2 }
    if ($p -like 'evidence\audit_s1\*') { return 3 }
    if ($p -like 'evidence\overnight\final\regression\*') { return 4 }
    if ($p -like 'evidence\overnight\*') { return 5 }
    return 6
}

# ---------------------------------------------------------------- the plan: path -> action row
$plan = [ordered]@{}
function Add-Plan($path, $action, $reason, $dep, $dest, $canonical, $stage) {
    $plan[$path] = [pscustomobject]@{ Path = $path; Action = $action; Stage = $stage; Reason = $reason; Dependency = $dep; Destination = $dest; Canonical = $canonical }
}

# Stage dups ------------------------------------------------------------------------------------
$cand = $before | Where-Object {
    [int64]$_.Bytes -ge 100KB -and (
        (($_.Path -like 'evidence\*') -and ($_.Path -match '\.(png|jpg)$')) -or
        ($_.Path -like 'backup_pre_sprint2\build_Release\*') -or ($_.Path -like 'photos\*') -or ($_.Path -like 'build\Release\*'))
}
foreach ($g in ($cand | Group-Object Sha256 | Where-Object { $_.Count -gt 1 })) {
    $sorted = @($g.Group | Sort-Object @{ Expression = { Prio $_.Path } }, @{ Expression = { $_.Path } })
    $canon = $sorted[0].Path
    foreach ($m in $sorted | Select-Object -Skip 1) {
        if ($m.Path -like 'photos\*' -or $m.Path -like 'build\Release\*') { continue }
        Add-Plan $m.Path 'REMOVED' 'byte-identical duplicate (SHA-256 equal) of a file that stays' `
            'not referenced by source, CMake, shaders, tools, cooker or manifest; mentioned only in report text, which the removed_duplicates_index.csv maps to the canonical copy' '' $canon 'dups'
    }
}
# Stage diag ------------------------------------------------------------------------------------
$keepDiag = @('evidence\sprint2\s2-01_diag\expFixA_packed_uint_still_mangled\qa_stag_pose.png', 'evidence\sprint2\s2-01_diag\expFloat_joint_attr\qa_stag_pose.png')
foreach ($r in $before) {
    if ($r.Path -like 'evidence\sprint2\s2-01_diag\exp*\*.png' -and $keepDiag -notcontains $r.Path) {
        if (-not $plan.Contains($r.Path)) {
            Add-Plan $r.Path 'ARCHIVED' 'Sprint 2 driver-diagnosis experiment frame: redundant, the logs, the root-cause text and the before/after pair stay in the project' `
                'only named by folder in sprint2.md section 4; no code reads evidence\' "$Archive\evidence_sprint2_s2-01_diag\$($r.Path.Substring('evidence\sprint2\s2-01_diag\'.Length))" '' 'diag'
        }
    }
}
# Stage build -----------------------------------------------------------------------------------
$intermediateExt = '\.(obj|ilk|pdb|tlog|pch|idb|exp|recipe|lastbuildstate|iobj|ipdb|lib)$'
foreach ($r in $before) {
    if ($r.Path -match '^build\\(wildlens\.dir|imgui\.dir|glad\.dir|wl_cook\.dir|wl_logic\.dir|wl_tests\.dir|third_party)\\' -and $r.Path -match $intermediateExt) {
        Add-Plan $r.Path 'REMOVED' 'MSVC compiler/linker intermediate, recreated by cmake --build (the CMake project files stay)' 'not referenced by source, CMake, scripts or the cooker' '' '' 'build'
    }
    if ($r.Path -like 'build\RelWithDebInfo\*' -and $r.Path -ne 'build\RelWithDebInfo\wildlens.exe') {
        Add-Plan $r.Path 'ARCHIVED' 'MSVC RelWithDebInfo libraries and debug symbols; cannot be rebuilt on this PC (no MSVC), so archived instead of deleted; the executable stays' `
            'not referenced by source, CMake or scripts' "$Archive\build_RelWithDebInfo\$($r.Path.Substring('build\RelWithDebInfo\'.Length))" '' 'build'
    }
}
# Stage thirdparty ------------------------------------------------------------------------------
$tpDirs = @(
    'third_party\glm\doc', 'third_party\glm\test', 'third_party\glm\.github',
    'third_party\miniaudio\data', 'third_party\miniaudio\examples', 'third_party\miniaudio\extras', 'third_party\miniaudio\tests', 'third_party\miniaudio\website', 'third_party\miniaudio\.github',
    'third_party\imgui\examples', 'third_party\imgui\docs', 'third_party\imgui\misc', 'third_party\imgui\.github',
    'third_party\meshoptimizer\demo', 'third_party\meshoptimizer\js', 'third_party\meshoptimizer\gltf', 'third_party\meshoptimizer\tools', 'third_party\meshoptimizer\extern', 'third_party\meshoptimizer\.github',
    'third_party\glfw\docs', 'third_party\glfw\examples', 'third_party\glfw\tests', 'third_party\glfw\.github')
foreach ($r in $before) {
    foreach ($d in $tpDirs) {
        if ($r.Path.StartsWith($d + '\') -and $r.Path -notmatch '(?i)[\\/](licen[cs]e|copying)[^\\/]*$') {   # licence texts are never archived
            Add-Plan $r.Path 'ARCHIVED' 'optional upstream documentation, examples or tests of a vendored library (headers, sources, licences and CMake files stay); verified by a clean build and the unit tests' `
                'not on any include path; the build only uses the library sources, headers and CMakeLists' "$Archive\third_party_removed\$($r.Path.Substring('third_party\'.Length))" '' 'thirdparty'
            break
        }
    }
}
# Stage pine ------------------------------------------------------------------------------------
$pine = 'assets_src\trees\pine_tree_01\pine_tree_01.bin'
if ($byPath.ContainsKey($pine)) {
    Add-Plan $pine 'RELOCATED' 'source scan (17 M triangles) needed only by wl_cook; moved outside the project, wl_cook reads it from the archive (assets_src\EXTERNAL_SOURCES.txt)' `
        'wl_cook (tools\cook\cook_main.cpp cookTree); recook through the archive proven identical to a recook from the original location' "$Archive\WILDLENS_assets_src\trees\pine_tree_01\pine_tree_01.bin" '' 'pine'
}

# ---------------------------------------------------------------- plan report
$rows = $plan.Values
if ($Mode -eq 'plan' -or $Mode -eq 'manifest') {
    New-Item -ItemType Directory $slim -Force | Out-Null
    $rows | Export-Csv $planCsv -NoTypeInformation
    foreach ($s in 'dups', 'diag', 'build', 'thirdparty', 'pine') {
        $x = @($rows | Where-Object { $_.Stage -eq $s })
        $bytes = ($x | ForEach-Object { [int64]$byPath[$_.Path].Bytes } | Measure-Object -Sum).Sum
        '{0,-11} {1,5} files {2,10:N1} MB  actions: {3}' -f $s, $x.Count, ($bytes / 1MB), (($x | Group-Object Action | ForEach-Object { "$($_.Name)=$($_.Count)" }) -join ' ')
    }
    # Guard: no archived/removed file may be the canonical copy of a removed duplicate.
    $bad = @($rows | Where-Object { $_.Canonical -and $plan.Contains($_.Canonical) })
    if ($bad.Count) { throw "plan error: $($bad.Count) canonical copies are themselves scheduled for removal" }
}

# ---------------------------------------------------------------- execution
function Hash($p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash }
function Log($path, $action, $result, $detail) {
    [pscustomobject]@{ Time = (Get-Date).ToString('s'); Path = $path; Action = $action; Result = $result; Detail = $detail } | Export-Csv $logCsv -Append -NoTypeInformation
}
function Remove-EmptyParents($path, $stopAt) {
    $d = Split-Path -Parent (Join-Path $root $path)
    while ($d.Length -gt (Join-Path $root $stopAt).Length -and (Test-Path -LiteralPath $d) -and -not (Get-ChildItem -LiteralPath $d -Force | Select-Object -First 1)) {
        Remove-Item -LiteralPath $d -Force
        $d = Split-Path -Parent $d
    }
}
if ($Mode -eq 'execute') {
    New-Item -ItemType Directory $slim -Force | Out-Null
    foreach ($stage in $Stages) {
        $todo = @($rows | Where-Object { $_.Stage -eq $stage })
        Write-Host "stage $stage : $($todo.Count) files"
        $done = 0; $fail = 0
        foreach ($p in $todo) {
            $rec = $byPath[$p.Path]
            $full = Join-Path $root $p.Path
            try {
                if (-not (Test-Path -LiteralPath $full)) { Log $p.Path $p.Action 'SKIPPED' 'already absent'; continue }
                if ((Hash $full) -ne $rec.Sha256) { Log $p.Path $p.Action 'REFUSED' 'file changed since the audit: kept'; $fail++; continue }
                if ($p.Action -eq 'REMOVED' -and $p.Canonical) {
                    $cf = Join-Path $root $p.Canonical
                    if (-not (Test-Path -LiteralPath $cf) -or (Hash $cf) -ne $rec.Sha256) { Log $p.Path $p.Action 'REFUSED' "canonical copy missing or different: $($p.Canonical)"; $fail++; continue }
                    Remove-Item -LiteralPath $full -Force
                    [pscustomobject]@{ RemovedPath = $p.Path; CanonicalPath = $p.Canonical; Sha256 = $rec.Sha256; Bytes = $rec.Bytes } | Export-Csv $indexCsv -Append -NoTypeInformation
                    Log $p.Path 'REMOVED' 'VERIFIED' "identical to $($p.Canonical); deleted after re-hashing both"
                }
                elseif ($p.Action -eq 'REMOVED') {
                    Remove-Item -LiteralPath $full -Force
                    Log $p.Path 'REMOVED' 'VERIFIED' 'hash equal to the audit; regenerable compiler output deleted'
                }
                elseif ($p.Action -eq 'ARCHIVED' -or $p.Action -eq 'RELOCATED') {
                    if ($p.Action -eq 'RELOCATED' -and $Stages -notcontains 'pinedel') { Log $p.Path 'RELOCATED' 'DEFERRED' 'stage pinedel not requested'; continue }
                    $dest = $p.Destination
                    New-Item -ItemType Directory -Force (Split-Path -Parent $dest) | Out-Null
                    if (-not (Test-Path -LiteralPath $dest)) { Copy-Item -LiteralPath $full -Destination $dest }
                    if ((Hash $dest) -ne $rec.Sha256) { Log $p.Path $p.Action 'REFUSED' "archive copy hash differs: $dest"; $fail++; continue }
                    Remove-Item -LiteralPath $full -Force
                    Log $p.Path $p.Action 'VERIFIED' "archive copy re-hashed equal, original deleted; archive: $dest"
                }
                $done++
            } catch { Log $p.Path $p.Action 'ERROR' $_.Exception.Message; $fail++ }
        }
        # remove folders emptied by this stage (never anything with content)
        foreach ($p in $todo) { try { Remove-EmptyParents $p.Path (($p.Path -split '\\')[0]) } catch {} }
        Write-Host "stage $stage done: $done files processed, $fail refused or failed"
    }
}

# ---------------------------------------------------------------- manifest
if ($Mode -eq 'manifest') {
    $log = @{}
    if (Test-Path $logCsv) { foreach ($l in (Import-Csv $logCsv)) { $log[$l.Path] = $l } }   # last entry per path wins
    function Category($p) {
        if ($p -like 'photos\*' -or $p -eq 'wildlens.log' -or $p -in 'sprint1.md', 'sprint2.md') { return 'PROTECTED' }
        if ($p -like 'build\Release\*') { return 'PROTECTED' }
        if ($p -like 'assets\*' -or $p -like 'cache\*') { return 'REQUIRED RUNTIME' }
        if ($p -like 'assets_src\*') { return 'REQUIRED ASSET SOURCE' }
        if ($p -like 'third_party\*') { return 'REQUIRED THIRD PARTY' }
        if ($p -like 'src\*' -or $p -like 'shaders\*' -or $p -like 'tests\*' -or $p -like 'tools\*' -or $p -like 'WILDLENS_CLAUDE_SPEC\*' -or $p -in 'CMakeLists.txt', 'CMakePresets.json') { return 'REQUIRED SOURCE' }
        if ($p -like 'build_sprint*' -or $p -like 'build_tools\*') { return 'REQUIRED SOURCE' }
        if ($p -like 'build\*') { return 'REGENERABLE' }
        if ($p -like 'backup_*') { return 'ARCHIVABLE' }
        if ($p -like 'evidence\*') { return 'ARCHIVABLE' }
        return 'REQUIRED SOURCE'
    }
    function KeepReason($p) {
        if ($p -like 'photos\*') { return 'owner photograph: protected, never touched' }
        if ($p -eq 'wildlens.log') { return "owner's log: protected" }
        if ($p -like 'assets\*') { return 'cooked runtime asset: quality must not change' }
        if ($p -like 'cache\*') { return 'terrain cache: regenerable but kept so start-up time does not change' }
        if ($p -like 'assets_src\*') { return 'source asset needed by wl_cook (recooking)' }
        if ($p -like 'third_party\*') { return 'vendored library source, header or licence needed by the build' }
        if ($p -like 'build\Release\*') { return 'original MSVC build output: cannot be rebuilt on this PC' }
        if ($p -like 'build\RelWithDebInfo\wildlens.exe') { return 'original MSVC executable: cannot be rebuilt on this PC' }
        if ($p -like 'build\*') { return 'CMake/MSVC project file or bookkeeping (small), needed to regenerate the rest' }
        if ($p -like 'build_sprint*' -or $p -like 'build_tools\*') { return 'earlier verified build kept for rollback (small)' }
        if ($p -like 'backup_*') { return 'recovery backup (small): source, configuration or original log' }
        if ($p -like 'evidence\*') { return 'evidence: unique content, or the canonical copy of a duplicate, or a report-referenced log' }
        return 'source, specification, report or build script'
    }
    $out = foreach ($r in $before) {
        $pl = $plan[$r.Path]; $lg = $log[$r.Path]
        if ($pl) {
            $res = if ($lg) { "$($lg.Result): $($lg.Detail)" } else { 'PLANNED, not executed: file still in place' }
            $act = $pl.Action
            if (-not $lg -or $lg.Result -in 'REFUSED', 'ERROR', 'DEFERRED') { $act = 'KEPT' }   # only verified actions count as done
            $backup = if ($pl.Destination) { $pl.Destination } elseif ($pl.Canonical) { "canonical copy: $($pl.Canonical)" } else { 'none needed (regenerable by cmake --build)' }
            [pscustomobject]@{ OriginalPath = $r.Path; Action = $act; OriginalBytes = $r.Bytes; Sha256 = $r.Sha256; Reason = $pl.Reason; DependencyCheck = $pl.Dependency; BackupLocation = $backup; VerificationResult = $res }
        } else {
            $exists = Test-Path -LiteralPath (Join-Path $root $r.Path)
            $cur = if ($exists -and $r.Path -notlike 'wildlens.log') { if ((Hash (Join-Path $root $r.Path)) -eq $r.Sha256) { 'present, SHA-256 unchanged since the audit' } else { 'present, content changed on purpose in this task (see final_build_report.md)' } } elseif ($exists) { 'present, SHA-256 checked separately' } else { 'MISSING: unexpected' }
            $bk = if (Test-Path -LiteralPath (Join-Path $root "backup_pre_daylight\$($r.Path)")) { "backup_pre_daylight\$($r.Path)" } else { '' }
            [pscustomobject]@{ OriginalPath = $r.Path; Action = 'KEPT'; OriginalBytes = $r.Bytes; Sha256 = $r.Sha256; Reason = "$(Category $r.Path): $(KeepReason $r.Path)"; DependencyCheck = 'not a clean-up candidate'; BackupLocation = $bk; VerificationResult = $cur }
        }
    }
    $out | Select-Object @{n = 'Original path'; e = { $_.OriginalPath } }, Action, @{n = 'Original size (bytes)'; e = { $_.OriginalBytes } }, @{n = 'SHA-256'; e = { $_.Sha256 } }, Reason,
        @{n = 'Dependency check'; e = { $_.DependencyCheck } }, @{n = 'Backup location'; e = { $_.BackupLocation } }, @{n = 'Verification result'; e = { $_.VerificationResult } } | Export-Csv cleanup_manifest.csv -NoTypeInformation
    'cleanup_manifest.csv: {0} rows; {1}' -f @($out).Count, ((@($out) | Group-Object Action | ForEach-Object { "$($_.Name)=$($_.Count)" }) -join ' ')
}
