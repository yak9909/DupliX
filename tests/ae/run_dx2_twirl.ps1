# DupliX 2: adding a macro does not twirl its slider open in the Effect Controls (the user, 12/08).
#   pwsh tests/ae/run_dx2_twirl.ps1
# No screen is captured: the plugin counts the texts AE lays out, by the module on the stack (DUPLIX2_TEXT_PROBE=2:
# AfterFXLib.dll draws the Effect Controls and the Timeline; Properties Palette.aex is the Properties panel), and logs
# them at each Random Seed change. The editor script (seed 6) exposes a value (80) as M1, so the hidden M1 row is
# shown and written.
#   PASS: M1's row is drawn after it; M1's slider is not (an open slider lays out its scale: -2000.0 / 2000.0 for 80).
#   Record: the Timeline twirled open ("エフェクト" / "コンポジットオプション" laid out after, never before). AE does
#   that when AEGP shows a hidden row; the user keeps it so (12/08, dev-log 6).
# -Two: two DupliX 2 (A, and B with the Circle preset) on one layer: both instances' rows get their names (with the
# macros' sliders made closed, run_dx2_rownames.ps1 saw no row of the second instance, 12/08)
param([int]$WaitSec = 5, [switch]$Two)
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
== seed 5 ==
uipreset Circle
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
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX2_TEXT_PROBE, env:DUPLIX2_TEST_SCRIPT -ErrorAction SilentlyContinue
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
    if ($Two) {
        Send-Step "setup_two" ($WaitSec * 2)
        Send-Step "seed_101" 1   # A's seed: the texts laid out so far, counted (DUPLIX2_TEXT_PROBE=2)
        Send-Step "move_b" 3
        Send-Step "seed_102" 1
    } else {
        Send-Step "setup" $WaitSec
        Send-Step "seed_101" 3   # the counts from here on: what the panels draw at rest
        Send-Step "seed_102" 1
        Send-Step "seed_6" $WaitSec   # M1 exposed (the editor script, written when idle)
        Send-Step "seed_103" 3
        Send-Step "seed_104" 1
    }
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
if ($Two) {
    $names = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "row names: effect (\S+) \[(.*)\]" | ForEach-Object { "$($_.Matches[0].Groups[1].Value) $($_.Matches[0].Groups[2].Value)" } | Sort-Object -Unique)
    $names
    $effects = @($names | ForEach-Object { ($_ -split " ")[0] } | Sort-Object -Unique)
    $ok = $effects.Count -eq 2 -and ($names -match "Radius") -and ($names -match "Spacing")
    Write-Host $(if ($ok) { "DX2 TWIRL TWO PASS" } else { "DX2 TWIRL TWO FAIL: rows of $($effects.Count) instance(s) got names" })
    exit $(if ($ok) { 0 } else { 1 })
}
# the counts by window: "before" (seeds 101, 102: at rest), "after" (103, 104: after M1 was exposed)
$win = ""; $before = @{}; $after = @{}
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -notmatch "text count: (.*)$") { continue }
    $x = $Matches[1]
    if ($x -match '^== seed (\d+)') { $win = $Matches[1]; continue }
    if ($x -match '^afterfxlib \[(.*)\] x\d+$') {
        if ($win -in "101", "102") { $before[$Matches[1]] = 1 }
        if ($win -in "103", "104") { $after[$Matches[1]] = 1 }
    }
}
$ok = $true
if (-not (Select-String -Path (Join-Path $out "plugin.log") -Pattern "write \(test script\).*1 of 1 macro stream\(s\) set" -Quiet)) {
    Write-Host "WRONG: the editor script did not write M1"; $ok = $false
}
if (-not $after.ContainsKey("M1 ")) { Write-Host "WRONG: M1's row was not drawn after it was exposed"; $ok = $false }
foreach ($t in "-2000.0", "2000.0") { if ($after.ContainsKey($t)) { Write-Host "WRONG: M1's slider was twirled open ($t laid out)"; $ok = $false } }
$tl = @("エフェクト", "コンポジットオプション" | Where-Object { $after.ContainsKey($_) -and -not $before.ContainsKey($_) })
Write-Host ("record: the Timeline twirled open after the macro was added: {0}" -f $(if ($tl.Count) { "yes (" + ($tl -join ", ") + ")" } else { "no" }))
Write-Host $(if ($ok) { "DX2 TWIRL PASS" } else { "DX2 TWIRL FAIL" })
exit $(if ($ok) { 0 } else { 1 })
