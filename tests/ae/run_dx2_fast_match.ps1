# DupliX 2 draws as DupliX's Fast (2D): the same one copy, turned and moved, seen by a moved camera (dx2_fast_match.jsx),
# compared pixel for pixel (check_dx2_fast_match.py). AE runs hidden; the steps are sent to the running AE so its
# idle hook writes each case's DupliX 2 editor script between them.
#   pwsh tests/ae/run_dx2_fast_match.ps1 [-Gpu]
# -Gpu: both draw on the GPU (CUDA) where they can (DupliX 2: one Source); +-1 in 8 bpc is allowed then (the GPU holds
# the homography in floats; DupliX's GPU differs from its CPU so too). Without it both draw on the CPU: no difference.
param([switch]$Gpu)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_fast_match"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_fast_match.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_fast_match.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_VERIFY_REVISION = "1"  # PreRender checks a graph found by its revision against the graph data
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_fast_match_script.txt"
# DupliX on the CPU, as DupliX 2 draws for now (DupliX's GPU differs from its CPU by a rounding: +-1 in 8 bpc)
if (-not $Gpu) { $env:DUPLIX_FAST_CPU = "1" }
$env:DUPLIX2_SHOW_ALL = "1"  # Layer 1 is set by the script before the graph reads it (a hidden row takes no value)
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX_FAST_CPU, env:DUPLIX2_SHOW_ALL -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$sec) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec $sec
}
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 3
    foreach ($i in 0..7) {
        Send-Step "case$i" 60
        Start-Sleep -Seconds 4  # the idle hook writes this case's editor script meanwhile
    }
    Send-Step "render" 120
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
Select-String -Path (Join-Path $out "plugin.log") -Pattern "dx2: (write|test script|prerender|render:)" | Select-Object -First 30 | ForEach-Object { $_.Line }
$gpuLines = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "dx2: render \(gpu\)").Count
Write-Host "DupliX 2 renders on the GPU: $gpuLines"
Write-Host ("revision mismatches (a graph written without its revision, or an older save): {0}" -f @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision mismatch").Count)
if (Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision stale" -Quiet) { Write-Host "revision: WRONG (a graph found by its revision was not the graph data: plugin.log)"; exit 1 }
& (Join-Path $root "spike\.venv\Scripts\python.exe") -I (Join-Path $PSScriptRoot "check_dx2_fast_match.py") $out $(if ($Gpu) { "gpu" })
exit $LASTEXITCODE
