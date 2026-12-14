# DupliX 2's Hidden by 3D Layers in other scenes than dx2_fast_match's case 7 (dx2_occ.jsx): per comp, the plugin's
# PreRender and draw lines (DUPLIX_OCC_TRACE=1) give the 3D layers read (N), the textures kept (M) and the occluders
# drawn with (K), in the viewer (full, half resolution) and saveFrameToPng. Investigation of the user's 12/07 report.
#   pwsh tests/ae/run_dx2_occ.ps1 [-Cases base,above,...] [-Gpu]
param([string[]]$Cases = @("base", "above", "self3d", "self3d_ref", "mid2d", "text", "shape", "fx", "nocam", "two", "precomp", "move", "r0", "r1", "r2"),
      [switch]$Gpu, [int]$WaitSec = 5)
$ErrorActionPreference = "Stop"
$Cases = @($Cases | ForEach-Object { $_ -split "," } | Where-Object { $_ })  # pwsh -File passes "a,b" as one string
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root ("build\test\dx2_occ" + $(if ($Gpu) { "_gpu" } else { "" }))
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_occ.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_occ.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX_OCC_TRACE = "1"
$env:DUPLIX_CACHE_SALT = [guid]::NewGuid().ToString()  # each run draws (AE's disk cache keeps the last run's frames)
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_fast_match_script.txt"
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX_OCC_TRACE, env:DUPLIX_CACHE_SALT, env:DUPLIX2_TEST_SCRIPT -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$wait) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    Add-Content (Join-Path $out "plugin.log") "== step $step"
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec 90
    if ($wait) { Start-Sleep -Seconds $wait }
}
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 3
    Send-Step "new" 1
    Send-Step $(if ($Gpu) { "gpu_on" } else { "gpu_off" }) 1
    foreach ($c in $Cases) {
        Send-Step "build_$c" 4   # the idle hook runs the editor script meanwhile
        Send-Step "view_$c" $WaitSec
        Send-Step "half_$c" $WaitSec
        Send-Step "png_$c" 0
    }
    Send-Step "close" 0
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
# per comp: the PreRender lines (N) and the draws (N, M, K) by step
$names = @{}
foreach ($l in Get-Content (Join-Path $out "jsx.log")) { if ($l -match "^comp (\S+) id (\d+) renderer (\S+)") { $names[$Matches[2]] = "$($Matches[1]) [$($Matches[3])]" } }
$step = ""
$rows = [ordered]@{}
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -like "== step *") { $step = $l.Substring(8); continue }
    if ($l -match "occ: (BEE|helpers|texture entry)") { Write-Host $l }
    $key = $null; $val = $null
    if ($l -match "occ trace: prerender comp (\d+) t=(\d+)/\d+ on (\d), (\d+) 3D") { $key = "$step comp $($Matches[1])"; $val = "pre N=$($Matches[4])" }
    elseif ($l -match "occ trace: prerender t=(\d+) setup (\d) hooks (\d)") { $key = "$step ?"; $val = "pre not read (setup $($Matches[2]) hooks $($Matches[3]))" }
    elseif ($l -match "occ trace: draw( \(gpu\))? comp (\d+) (\d+x\d+), (\d+) 3D layer\(s\), (\d+) texture\(s\) kept, (\d+) occluder") {
        $key = "$step comp $($Matches[2])"; $val = "draw$($Matches[1]) $($Matches[3]) N=$($Matches[4]) M=$($Matches[5]) K=$($Matches[6])"
    }
    if ($key) { if (-not $rows.Contains($key)) { $rows[$key] = @() }; $rows[$key] += $val }
}
foreach ($k in $rows.Keys) {
    $id = if ($k -match "comp (\d+)$") { $Matches[1] } else { "" }
    Write-Host ("{0} {1}: {2}" -f $k, $names[$id], (($rows[$k] | Select-Object -Unique) -join "; "))
}
$tex = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "occ trace: texture layer").Count
Write-Host "texture entry point calls: $tex"
# the verdict per comp (by its id: a render of the previous comp can come in the next step)
#   hidden: every draw has a texture and an occluder per 3D layer; none: no 3D layer is read (the layers above, or a
#   2D layer between: AE's 3D group ends there); limit: Advanced 3D (Calder) asks no texture through these entry points
$expect = @{ above = "none"; mid2d = "none"; r1 = "limit"; self3d_ref = "limit" }
$ok = $true
foreach ($id in $names.Keys) {
    $name = ($names[$id] -split " ")[0]
    $want = if ($expect.ContainsKey($name)) { $expect[$name] } else { "hidden" }
    $pre = @(); $draws = @()
    foreach ($k in $rows.Keys) {
        if ($k -notmatch "comp $id$") { continue }
        foreach ($v in $rows[$k]) {
            if ($v -match "^pre N=(\d+)") { $pre += [int]$Matches[1] }
            elseif ($v -match "N=(\d+) M=(\d+) K=(\d+)") { $draws += ,@([int]$Matches[1], [int]$Matches[2], [int]$Matches[3]) }
        }
    }
    $bad = switch ($want) {
        "hidden" { -not $draws -or @($draws | Where-Object { $_[1] -lt $_[0] -or $_[2] -lt $_[0] }).Count -gt 0 }
        "none" { @($pre | Where-Object { $_ -ne 0 }).Count -gt 0 }
        "limit" { $false }
    }
    $txt = ($draws | ForEach-Object { "N={0} M={1} K={2}" -f $_[0], $_[1], $_[2] } | Select-Object -Unique) -join ", "
    Write-Host ("{0,-9} want {1,-6} {2}: draws {3}" -f $name, $want, $(if ($bad) { "WRONG" } else { "ok" }), $(if ($txt) { $txt } else { "none" }))
    if ($bad) { $ok = $false }
}
# self3d against the layer itself cut by AE (self3d_ref). A record only, not the verdict: Fast (2D) on a 3D layer is
# moved in 3D again by AE (the copy comes out smaller, 12/07, before and after the capture fix); no rule for it yet
$a = Join-Path $out "self3d.png"; $b = Join-Path $out "self3d_ref.png"
if ((Test-Path $a) -and (Test-Path $b)) {
    $py = Join-Path $root "spike\.venv\Scripts\python.exe"
    $cmp = & $py -I -c "import sys; from PIL import Image, ImageChops; a=Image.open(sys.argv[1]).convert('RGBA'); b=Image.open(sys.argv[2]).convert('RGBA'); d=ImageChops.difference(a,b); px=[max(p) for p in d.getdata()]; print(sum(1 for v in px if v>0), max(px) if px else 0, a.size, b.size)" $a $b
    Write-Host "self3d vs self3d_ref (record): pixels differing, max difference, sizes: $cmp"
}
Write-Host $(if ($ok) { "DX2 OCC PASS" } else { "DX2 OCC FAIL" })
exit $(if ($ok) { 0 } else { 1 })
