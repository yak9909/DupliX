# DupliX 2: a value dragged in the editor shows in the comp viewer while it is dragged, and one Ctrl+Z undoes the
# whole drag (the user, 11/30). The editor is driven by dx2_drag_editor.txt (its test script) inside AE.
#   pwsh tests/ae/run_dx2_drag.ps1
# Reads the effect's dump (one block per PreRender) and its log: renders with Count X 7 and 11 while the drag goes on
# (before its release), 15 after it, and 3 again after one undo.
param([int]$WaitSec = 25)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_drag"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_drag.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_live.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_VERIFY_REVISION = "1"  # PreRender checks a graph found by its revision against the graph data
$env:DUPLIX2_DUMP = Join-Path $out "dump.txt"
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_live_script.txt"
$env:DUPLIX2_EDITOR_TEST = Join-Path $PSScriptRoot "dx2_drag_editor.txt"
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX2_DUMP, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX2_EDITOR_TEST -ErrorAction SilentlyContinue
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 3
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") "setup"
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_setup.txt") -TimeoutSec 60
    # the editor's test script runs meanwhile (the comp's viewer draws each write by itself)
    $deadline = (Get-Date).AddSeconds($WaitSec)
    while ((Get-Date) -lt $deadline -and -not (Select-String -Path (Join-Path $out "plugin.log") -Pattern "EDITOR TEST (PASS|FAIL)" -Quiet)) { Start-Sleep -Seconds 1 }
    # closed without saving (a modified project made AE ask where to save it when it was closed: 11/30)
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
$log = Get-Content (Join-Path $out "plugin.log")
$log | Select-String -Pattern "dx2: (write|editor test|EDITOR|editor: (undo|the graph changed))" | ForEach-Object { $_.Line -replace '^\[([^\]]*)\]\[[^\]]*\] dx2: ', '$1 ' }
# the element counts of the PreRenders, in order
$counts = @(); $cur = -1
foreach ($l in Get-Content (Join-Path $out "dump.txt")) {
    if ($l -like "t *") { if ($cur -ge 0) { $counts += $cur }; $cur = 0; continue }
    if ($l -like "e *") { $cur++ }
}
if ($cur -ge 0) { $counts += $cur }
Write-Host ("PreRenders: {0}" -f ($counts -join ", "))
$ok = $true
$liveWrites = @($log | Select-String -Pattern "write \(drag value, live\)").Count
if ($liveWrites -lt 2) { Write-Host "WRONG: $liveWrites write(s) while the value was dragged"; $ok = $false }
# Count X 7 and 11 (x 5 rows) drawn while it was dragged, 15 x 5 after
foreach ($n in 35, 55, 75) { if (-not ($counts -contains $n)) { Write-Host "WRONG: no render with $n elements"; $ok = $false } }
if (-not ($log | Select-String -Pattern "undone first" -Quiet)) { Write-Host "WRONG: the drag's writes were not made one undo step"; $ok = $false }
if (-not ($log | Select-String -Pattern "EDITOR TEST PASS" -Quiet)) { Write-Host "WRONG: the editor's checks (one Ctrl+Z puts Count X back to 3)"; $ok = $false }
Write-Host ("revision mismatches (a graph written without its revision, or an older save): {0}" -f @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision mismatch").Count)
if (Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision stale" -Quiet) { Write-Host "revision: WRONG (a graph found by its revision was not the graph data: plugin.log)"; $ok = $false }
Write-Host $(if ($ok) { "DX2 DRAG PASS" } else { "DX2 DRAG FAIL" })
exit $(if ($ok) { 0 } else { 1 })
