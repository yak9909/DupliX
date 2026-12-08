# DupliX 2: does adding a macro twirl the Timeline or the Effect Controls open? (the user, 12/08)
#   pwsh tests/ae/run_dx2_twirl.ps1 [-NoUi] [-NoAegp]
# No screen is captured: the plugin counts the texts each panel lays out (DUPLIX2_TEXT_PROBE=2: the Timeline is
# Properties Palette.aex, the Effect Controls AfterFXLib.dll) and logs them at each Random Seed change. The editor
# script (seed 6) exposes a value as M1, so the hidden M1 row is shown and written. After it, a panel that lays out
# "M1" draws that row. -NoUi / -NoAegp: a row is shown without PF_UpdateParamUI / without AEGP's HIDDEN flag (which
# of the two twirls a panel open).
# -NoMacroWrite: the exposed value is not written into M1 (the graph and the revision are).
param([switch]$NoUi, [switch]$NoAegp, [switch]$NoMacroWrite, [int]$WaitSec = 5)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_twirl"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
for ($w = 0; $w -lt 30 -and (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue); $w++) { Start-Sleep -Seconds 1 }
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_twirl.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_twirl.jsx") $jsx -Force
$script = Join-Path $out "twirl_script.txt"
Set-Content -Encoding utf8NoBOM $script @"
== seed 6 ==
code
g = grid(count_x: i1, count_y: i1, spacing_x: m2, spacing_y: m2)
s = g |> set_scale(scale: m3 / 100)
p = line(2, offset: vec(0, 0, 80))
h = place(s, p)
output(h)
end
expose p offset.z
"@
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_TEXT_PROBE = "2"
$env:DUPLIX2_TEST_SCRIPT = $script
if ($NoUi) { $env:DUPLIX2_TEST_SHOW_NO_UI = "1" }
if ($NoAegp) { $env:DUPLIX2_TEST_SHOW_NO_AEGP = "1" }
if ($NoMacroWrite) { $env:DUPLIX2_TEST_NO_MACRO_WRITE = "1" }
if ($env:TWIRL_UNDOABLE) { $env:DUPLIX2_TEST_SHOW_UNDOABLE = "1" }
if ($env:TWIRL_NO_WRITE_SHOW) { $env:DUPLIX2_TEST_NO_WRITE_SHOW = "1" }
if ($env:TWIRL_UI_ONLY) { $env:DUPLIX2_TEST_HIDE_UI_ONLY = "1" }
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX2_TEXT_PROBE, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX2_TEST_SHOW_NO_UI, env:DUPLIX2_TEST_SHOW_NO_AEGP,
    env:DUPLIX2_TEST_NO_MACRO_WRITE -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$wait) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec 60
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
    Send-Step "setup" $WaitSec
    Send-Step "seed_101" 3   # the counts from here on: what the panels draw at rest
    Send-Step "seed_102" 1
    Send-Step "seed_6" $WaitSec   # M1 exposed (the editor script, written when idle)
    Send-Step "seed_103" 3
    Send-Step "seed_104" 1
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
Select-String -Path (Join-Path $out "plugin.log") -Pattern "text count:|script|expose" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' }
