# Downloads the raw source assets into assets_src/ (not needed at runtime; the cooker reads them).
# Re-runnable: existing non-empty files are skipped. See assets/manifest.json for provenance.
param([string]$Root = (Join-Path $PSScriptRoot '..\assets_src'))
$ErrorActionPreference = 'Continue'
$Root = [IO.Path]::GetFullPath($Root)
New-Item -ItemType Directory -Force $Root | Out-Null
$h = @{ 'User-Agent' = 'wildlens-dev' }

function Get-File($url, $dest) {
    if ((Test-Path $dest) -and (Get-Item $dest).Length -gt 1024) { return }
    New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null
    curl.exe -sSL --retry 4 --max-time 3000 -A 'wildlens-dev' -o $dest $url
    Write-Output ("got {0} ({1:N1} MB)" -f (Split-Path $dest -Leaf), ((Get-Item $dest).Length / 1MB))
}

# --- Red deer, fox, hare, heron, mallard: dcramer/terra (MIT repository, Tripo-generated meshes, procedural rigs)
$terra = 'https://media.githubusercontent.com/media/dcramer/terra/main/assets/models'
foreach ($c in 'RedDeerStag', 'RedDeerHind', 'RedDeerCalf', 'Fox', 'MountainHare', 'Heron', 'Mallard', 'Ptarmigan') {
    Get-File "$terra/creatures/$c.glb" "$Root\animals\$c.glb"
}
# --- African elephant: "Rigged African Elephant Bull" by AnimalAnimator.com, CC BY 4.0 (GitHub release v3.0; licence and citation alongside)
$ele = 'https://github.com/animalanimator/african-elephant-rig-blender'
Get-File "$ele/releases/download/v3.0/african-elephant-bull-rigged-animated.glb" "$Root\animals\AfricanElephantBull.glb"
foreach ($f in 'LICENSE', 'README.md', 'CITATION.cff') { Get-File "https://raw.githubusercontent.com/animalanimator/african-elephant-rig-blender/main/$f" "$Root\animals\sources\AfricanElephantBull_$f" }
# --- Rocks, ferns, stump: Poly Haven scans (CC0) as decimated by terra
foreach ($c in 'boulder_1', 'fern', 'stump', 'mossy_rock_a_1', 'mossy_rock_a_2', 'mossy_rock_a_3', 'mossy_rock_b_1', 'mossy_rock_b_2', 'mossy_rock_b_3') {
    Get-File "$terra/nature/forest/$c.glb" "$Root\nature\$c.glb"
}

# --- Terrain PBR layers: Poly Haven (CC0)
$tex = 'withered_grass', 'leafy_grass', 'brown_mud_leaves_01', 'rock_face_03', 'dry_river_pebbles', 'forest_floor', 'rocks_ground_02', 'mossy_rock'
foreach ($t in $tex) {
    $f = Invoke-RestMethod "https://api.polyhaven.com/files/$t" -Headers $h
    Get-File $f.Diffuse.'2k'.jpg.url "$Root\terrain\$t\diff.jpg"
    Get-File $f.nor_gl.'2k'.jpg.url "$Root\terrain\$t\nor.jpg"
    Get-File $f.arm.'2k'.jpg.url "$Root\terrain\$t\arm.jpg"
}

# --- Trees: Poly Haven (CC0). The pine .bin is ~905 MB of raw geometry; the cooker reduces it.
foreach ($m in 'fir_sapling', 'pine_sapling_small', 'pine_tree_01') {
    $f = Invoke-RestMethod "https://api.polyhaven.com/files/$m" -Headers $h
    $g = $f.gltf.'1k'.gltf
    Get-File $g.url "$Root\trees\$m\$m.gltf"
    foreach ($p in $g.include.PSObject.Properties) { Get-File $p.Value.url "$Root\trees\$m\$($p.Name)" }
}
# --- Real-world data for Glen Affric: Copernicus DEM GLO-30 and one cloud-free Sentinel-2 true-colour scene.
foreach ($t in 'N57_00_W005', 'N57_00_W006') {
    Get-File "https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_${t}_00_DEM/Copernicus_DSM_COG_10_${t}_00_DEM.tif" "$Root\realworld\dem_$t.tif"
}
Get-File 'https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/30/V/UJ/2024/9/S2A_30VUJ_20240918_0_L2A/TCI.tif' "$Root\realworld\s2_20240918_TCI.tif"
Write-Output 'FETCH COMPLETE'
