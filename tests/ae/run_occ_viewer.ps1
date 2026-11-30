# Hidden by 3D Layers in the comp viewer (tests/ae/occ_viewer.jsx): each Fast (2D) draw the viewer asks for (full
# resolution, half, another frame) finds the 3D layer's texture of its frame (the plugin's "occ: fast draw" lines,
# DUPLIX_OCC_TRACE=1: occluders > 0 and textures kept > 0).
#   pwsh tests/ae/run_occ_viewer.ps1
#   pwsh tests/ae/run_occ_viewer.ps1 -Big   timing: 1920 x 1080, 300 copies, motion blur 16 samples; the viewer at
#                                          frames 3, 9, 15, 21, 27 at full resolution, the plugin's draw times
param([int]$WaitSec = 5, [switch]$Big)
$env:DUPLIX_OCC_BIG = if ($Big) { "1" } else { $null }
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\occ_viewer"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_occ_viewer.jsx"
Copy-Item (Join-Path $PSScriptRoot "occ_viewer.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX_OCC_TRACE = "1"
# a new salt every run: AE's disk cache gave the frames an earlier run of the same build drew, and the viewer asked for
# no draw at all (11/30)
$env:DUPLIX_CACHE_SALT = [guid]::NewGuid().ToString()
$ae = Start-AeHidden -Exe $exe -Arguments ""
$env:DUPLIX_LOG = $null; $env:DUPLIX_OCC_TRACE = $null; $env:DUPLIX_CACHE_SALT = $null
function Send-Step([string]$step) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    Add-Content (Join-Path $out "plugin.log") "== step $step"
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec 60
    Start-Sleep -Seconds $WaitSec  # the viewer draws meanwhile
}
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 2
    $steps = if ($Big) { @("setup", "full", "f3", "f9", "f15", "f21", "f27") } else { @("setup", "half", "time", "full") }
    foreach ($s in $steps) { Send-Step $s }
    Send-Step "close"
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
if ($Big) {
    $d = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "occ: fast draw( \(gpu\))? 1920x1080.*: ([\d.]+) ms" | ForEach-Object { $_.Line -replace '^.*occ: ', '' })
    $d
    $ms = $d | ForEach-Object { if ($_ -match ': ([\d.]+) ms$') { [double]$Matches[1] } }
    if ($ms) { "draws {0}, mean {1:N1} ms, min {2:N1}, max {3:N1}" -f $ms.Count, ($ms | Measure-Object -Average).Average, ($ms | Measure-Object -Minimum).Minimum, ($ms | Measure-Object -Maximum).Maximum }
    exit 0
}
$step = ""; $res = @{}
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -like "== step *") { $step = $l.Substring(8); $res[$step] = @(); continue }
    if ($l -match "occ: fast draw (?:\(gpu\) )?(\d+)x(\d+) t=(\d+), \d+ sample\(s\), \d+ copies, (\d+) occluder\(s\) \((\d+) texture") {
        $res[$step] += ,@([int]$Matches[1], [int]$Matches[2], [int]$Matches[3], [int]$Matches[4], [int]$Matches[5])
    }
}
$ok = $true
foreach ($s in "half", "time", "full") {
    $d = $res[$s]
    $txt = ($d | ForEach-Object { "{0}x{1} t={2} occ={3} tex={4}" -f $_[0], $_[1], $_[2], $_[3], $_[4] }) -join "; "
    Write-Host ("{0}: {1}" -f $s, $(if ($txt) { $txt } else { "no draw" }))
    if (-not $d -or ($d | Where-Object { $_[3] -lt 1 -or $_[4] -lt 1 })) { Write-Host "  WRONG: a draw without the 3D layer's texture"; $ok = $false }
}
Write-Host $(if ($ok) { "OCC VIEWER PASS" } else { "OCC VIEWER FAIL" })
exit $(if ($ok) { 0 } else { 1 })
