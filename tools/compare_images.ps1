# Pixel-by-pixel comparison of the PNG files with equal names in two folders (decoded RGB, so PNG metadata such as the creation time is ignored).
#   powershell -File tools\compare_images.ps1 -A evidence\...\regression_pre_cleanup\evidence -B evidence\...\regression_final\evidence [-Out result.csv]
param([Parameter(Mandatory = $true)][string]$A, [Parameter(Mandatory = $true)][string]$B, [string]$Out = "")
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
public static class WlCmp {
    public static long[] Compare(byte[] a, byte[] b) {
        long diff = 0, sum = 0, max = 0;
        for (int i = 0; i < a.Length; i++) { long d = a[i] > b[i] ? a[i] - b[i] : b[i] - a[i]; if (d != 0) { diff++; sum += d; if (d > max) max = d; } }
        return new long[] { diff, sum, max };
    }
}
"@
function Pixels($path) {
    $bmp = New-Object System.Drawing.Bitmap($path)
    try {
        $rect = New-Object System.Drawing.Rectangle(0, 0, $bmp.Width, $bmp.Height)
        $data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
        $n = [math]::Abs($data.Stride) * $bmp.Height
        $buf = New-Object byte[] $n
        [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $buf, 0, $n)
        $bmp.UnlockBits($data)
        return @{ W = $bmp.Width; H = $bmp.Height; Buf = $buf }
    } finally { $bmp.Dispose() }
}
$rows = foreach ($f in Get-ChildItem $A -Filter *.png -File -Recurse) {
    $rel = $f.FullName.Substring((Resolve-Path $A).Path.Length + 1)
    $g = Join-Path $B $rel
    if (-not (Test-Path $g)) { [pscustomobject]@{ File = $rel; Size = ''; Identical = 'MISSING in B'; DifferingBytes = ''; MeanAbsDiff = ''; MaxDiff = '' }; continue }
    $pa = Pixels $f.FullName; $pb = Pixels $g
    if ($pa.W -ne $pb.W -or $pa.H -ne $pb.H) { [pscustomobject]@{ File = $rel; Size = "$($pa.W)x$($pa.H) vs $($pb.W)x$($pb.H)"; Identical = 'SIZE DIFFERS'; DifferingBytes = ''; MeanAbsDiff = ''; MaxDiff = '' }; continue }
    $r = [WlCmp]::Compare($pa.Buf, $pb.Buf)   # diff count, sum of absolute differences, maximum difference
    [pscustomobject]@{ File = $rel; Size = "$($pa.W)x$($pa.H)"; Identical = ($r[0] -eq 0); DifferingBytes = $r[0]; MeanAbsDiff = [math]::Round($r[1] / [double]$pa.Buf.Length, 5); MaxDiff = $r[2] }
}
$rows | Format-Table -AutoSize | Out-String -Width 200
if ($Out) { $rows | Export-Csv $Out -NoTypeInformation }
