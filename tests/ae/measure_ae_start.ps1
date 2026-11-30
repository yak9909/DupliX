# How long After Effects takes to start on the hidden desktop: from CreateProcess to its main window shown, and to a
# script answering (tests/ae/ping.jsx). Prints seconds. Used to see what the tests wait for (11/30).
#   pwsh tests/ae/measure_ae_start.ps1 [-Fonts all|none|log|"Yu Gothic;Times"]   (default: as the tests, none)
#   DUPLIX_AE_SAMPLE=1: the main thread's stack every 0.5 s in build\test\ae_start\aefonts.log (with -Fonts log)
param([string]$Fonts = "", [string]$Hooks = "", [int]$TimeoutSec = 150)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$out = Join-Path $root "build\test\ae_start"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
if ($Fonts) { $env:DUPLIX_AE_FONTS = $Fonts; $env:DUPLIX_AE_FONTS_LOG = Join-Path $out "aefonts.log" }
if ($Hooks) { $env:DUPLIX_AE_FONTS_HOOKS = $Hooks }
$t0 = Get-Date
$ae = Start-AeHidden -Exe $exe -Arguments ""
$env:DUPLIX_AE_FONTS = $null; $env:DUPLIX_AE_FONTS_HOOKS = $null
try {
    $shown = $null
    for ($j = 0; $j -lt $TimeoutSec * 4 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Milliseconds 250
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $shown = Get-Date; break }
    }
    if (-not $shown) { throw "AE did not finish starting" }
    $jsx = Join-Path $env:TEMP "duplix_ping.jsx"
    Set-Content -Encoding utf8NoBOM $jsx "var f = new File(`$.getenv('DUPLIX_TEST_DIR') + '/step_done_ping.txt'); f.open('w'); f.writeln('ok'); f.close();"
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_ping.txt") -TimeoutSec 120
    $answered = Get-Date
    "window {0:N1} s, script {1:N1} s" -f ($shown - $t0).TotalSeconds, ($answered - $t0).TotalSeconds
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
