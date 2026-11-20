# Rebuilds the plains zebra's body, skeleton, skin weights and textures from the museum photograph.
#   powershell -File tools\zebra\make_zebra.ps1 [-Python <python with numpy, scipy, pillow, opencv-python-headless>]
# Reads  assets_src\animals\zebra\sources\LM392_side_3840.png ; writes assets_src\animals\zebra\ (Zebra_body.bin, Zebra_rig.txt, Zebra_base.png, Zebra_normal.png, Zebra_orm.png).
# Then cook it:  wl_cook assets_src assets safari Zebra   (the cooker reads those files; see tools/cook/safari_models.inl).
param([string]$Python = "D:\wl_toolchain\venv_ai\Scripts\python.exe")
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
& $Python -X utf8 prepare_photo.py
if ($LASTEXITCODE -ne 0) { throw "prepare_photo failed" }
& $Python -X utf8 finish_zebra.py
if ($LASTEXITCODE -ne 0) { throw "finish_zebra failed" }
