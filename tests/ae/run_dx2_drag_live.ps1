# DupliX 2: a value dragged in the editor WITHOUT A STOP shows in the comp viewer while it is dragged (the user, 12/01:
# it only showed when the mouse stopped). The editor is driven by dx2_drag_live_editor.txt: a move posted every 8 ms
# for 2 s from another thread (as a hand's mouse), then 600 ms still, then the release.
#   pwsh tests/ae/run_dx2_drag_live.ps1
# From the plugin's log (timed): the live writes and the PreRenders between "drag start" and "drag end" (the mouse
# moving): several of each, spread over the 2 s (not only at the end).
param([int]$WaitSec = 25)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_drag_live"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_drag_live.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_live.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_VERIFY_REVISION = "1"  # PreRender checks a graph found by its revision against the graph data
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_live_script.txt"
$env:DUPLIX2_EDITOR_TEST = Join-Path $PSScriptRoot "dx2_drag_live_editor.txt"
$env:DUPLIX2_IDLE_LOG = "1"
$ae = Start-AeHidden -Exe $exe -Arguments ""
$env:DUPLIX_LOG = $null; $env:DUPLIX2_TEST_SCRIPT = $null; $env:DUPLIX2_EDITOR_TEST = $null; $env:DUPLIX2_IDLE_LOG = $null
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
    $deadline = (Get-Date).AddSeconds($WaitSec)
    while ((Get-Date) -lt $deadline -and -not (Select-String -Path (Join-Path $out "plugin.log") -Pattern "EDITOR TEST (PASS|FAIL)" -Quiet)) { Start-Sleep -Seconds 1 }
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
# timed lines: "[HH:mm:ss.fff][tid] dx2: ..."
function T([string]$line) { [TimeSpan]::Parse(($line -replace '^\[([^\]]*)\].*$', '$1')).TotalMilliseconds }
$log = @(Get-Content (Join-Path $out "plugin.log"))
$start = $log | Where-Object { $_ -match "editor test: drag start" } | Select-Object -First 1
$end = $log | Where-Object { $_ -match "editor test: drag end" } | Select-Object -First 1
if (-not $start -or -not $end) { Write-Host "WRONG: the drag did not run"; Write-Host "DX2 DRAG LIVE FAIL"; exit 1 }
$t0 = T $start; $t1 = T $end
$during = { param($p) @($log | Where-Object { $_ -match $p } | Where-Object { $t = T $_; $t -gt $t0 -and $t -le $t1 } | ForEach-Object { [int]((T $_) - $t0) }) }
$writes = & $during "dx2: write \(drag value, live\)"
$renders = & $during "dx2: prerender:"
$idles = & $during "dx2: idle:"
Write-Host ("drag {0:N0} ms; live writes at +{1} ms; prerenders at +{2} ms" -f ($t1 - $t0), ($writes -join ", "), ($renders -join ", "))
$ok = $true
# while it moved: writes and renders spread over the drag (at least 5 each, one in each half)
foreach ($k in @(@{n = "live writes"; v = $writes }, @{n = "prerenders"; v = $renders })) {
    $v = $k.v
    $half = ($t1 - $t0) / 2
    if ($v.Count -lt 5 -or -not ($v | Where-Object { $_ -lt $half }) -or -not ($v | Where-Object { $_ -ge $half })) {
        Write-Host ("WRONG: {0} while the mouse moved: {1}" -f $k.n, $v.Count); $ok = $false
    }
}
if (-not ($log | Select-String -Pattern "EDITOR TEST PASS" -Quiet)) { Write-Host "WRONG: the editor's checks (Count X 43 after the drag, 3 after one Ctrl+Z)"; $ok = $false }
# the release's write undid all the live writes first (one undo step for the drag)
$all = @($log | Where-Object { $_ -match "dx2: write \(drag value, live\)" }).Count
$rel = $log | Where-Object { $_ -match "dx2: write \(drag value\):" } | Select-Object -Last 1
Write-Host ("live writes {0}; release: {1}" -f $all, ($rel -replace '^.*dx2: ', ''))
if ($rel -notmatch "the drag's $all write\(s\) undone first") { Write-Host "WRONG: the release did not undo the drag's $all live writes first"; $ok = $false }
if ($log | Select-String -Pattern "no current context|set 3 " -Quiet) { Write-Host "WRONG: an AEGP call outside AE's context"; $ok = $false }
Write-Host ("revision mismatches (a graph written without its revision, or an older save): {0}" -f @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision mismatch").Count)
if (Select-String -Path (Join-Path $out "plugin.log") -Pattern "revision stale" -Quiet) { Write-Host "revision: WRONG (a graph found by its revision was not the graph data: plugin.log)"; $ok = $false }
Write-Host $(if ($ok) { "DX2 DRAG LIVE PASS" } else { "DX2 DRAG LIVE FAIL" })
exit $(if ($ok) { 0 } else { 1 })
