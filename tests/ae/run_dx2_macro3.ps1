# DupliX 2: three-component macro streams, editor writes, and Disk IDs across the layout change.
# On the old layout, -RecordPreviousLayout creates the test fixture before the macro3 checks (RED).
# On the new layout, -CheckPreviousLayout also opens a copy of that generated fixture.
# The fixture (build/test/dx2_macro3/previous-layout.aep) is not tracked. To make it again: export 7db4c32 (the layout
# before Task 6) with git archive, build its src/v2/duplix2.vcxproj (Release x64, AE_PLUGIN_BUILD_DIR set to a scratch
# folder), copy that DupliX2.aex over dev_plugins/DupliX2.aex, run this script with -RecordPreviousLayout, then
# rebuild v2 from this tree (tools/build.ps1 -Target v2) to put the current DupliX2.aex back.
param([switch]$RecordPreviousLayout, [switch]$CheckPreviousLayout)
$ErrorActionPreference = "Stop"
if ($RecordPreviousLayout -and $CheckPreviousLayout) { throw "Choose one layout phase" }
$root = Resolve-Path (Join-Path $PSScriptRoot "../..")
$base = Join-Path $root "build/test/dx2_macro3"
$out = Join-Path $base ([guid]::NewGuid().ToString("N"))
$null = New-Item -ItemType Directory -Force $out
$previous = Join-Path $base "previous-layout.aep"
. (Join-Path $root "spike/tools/ae_bg.ps1")
. (Join-Path $root "spike/tools/ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
if ($CheckPreviousLayout -and -not (Test-Path -LiteralPath $previous)) { throw "Record the previous-layout fixture first" }
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP ("duplix_dx2_macro3_" + [guid]::NewGuid().ToString("N") + ".jsx")
$reopen = Join-Path $out "reopen.aep"
$oldCopy = [IO.Path]::ChangeExtension($jsx, ".previous.aep")
Copy-Item (Join-Path $PSScriptRoot "dx2_macro3.jsx") $jsx
$script = Join-Path $PSScriptRoot "dx2_macro3_script.txt"  # the editor scripts (checked by check_scripts.ps1)
$ae = $null
function Start-FixtureAe([string]$project = "") {
    if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running." }
    $null = Repair-AeCrashState
    $env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
    $env:DUPLIX_LOG = Join-Path $out "plugin.log"
    $env:DUPLIX2_DUMP = Join-Path $out "dump.txt"
    $env:DUPLIX2_TEXT_PROBE = '1'
    $env:DUPLIX2_IDLE_LOG = '1'
    if (-not $project) {
        $env:DUPLIX2_TEST_SCRIPT = $script
        $env:DUPLIX2_SHOW_ALL = '1'
    }
    try {
        $script:ae = Start-AeHidden -Exe $exe -Arguments $project
    } finally {
        Remove-Item env:DUPLIX_LOG, env:DUPLIX2_DUMP, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX_TEST_DIR, env:DUPLIX2_SHOW_ALL, env:DUPLIX2_TEXT_PROBE, env:DUPLIX2_IDLE_LOG -ErrorAction SilentlyContinue
    }
    $ready = $false
    $title = if ($project) { [IO.Path]::GetFileNameWithoutExtension($project) } else { "" }
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object {
            $_.Visible -and $_.Class -like "AE_CApplication*" -and (-not $title -or $_.Title -like "*$title*")
        }) {
            $ready = $true
            break
        }
        if (Get-AeHiddenDialogs | Where-Object Blocking) { break }
        Start-Sleep -Seconds 3
    }
    if (-not $ready) { throw "AE did not finish starting" }
}
function Stop-FixtureAe {
    if ($ae) {
        foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: [{0}] {1}" -f $d.Title, $d.Text) }
        # AE's own check failing ({no current context}, dev-log 6): its main thread's stack while the alert is up, taken
        # only now (a watcher running alongside changed the timing and the alert did not come: 12/14)
        $snap = Join-Path $root "build/test/stack_snapshot.exe"
        if (-not $ae.HasExited -and (Test-Path $snap) -and
            (Get-AeModalWindows -ProcessId $ae.Id | Where-Object { -not $_.Title -and $_.Text -match "no current context" })) {
            & $snap $ae.Id > (Join-Path $out "alert-stack.txt")
            Write-Host ("alert stack: " + (Join-Path $out "alert-stack.txt"))
        }
        if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
        $script:ae = $null
    }
    $null = Repair-AeCrashState
}
try {
    Start-FixtureAe
    function Send-Step([string]$step, [int]$sec = 90) {
        Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
        $done = Join-Path $out "step_done_$step.txt"
        $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done $done -TimeoutSec $sec
        if ((Get-Content $done -Raw).Trim() -ne "ok") { throw "AE step failed: $step" }
    }
    if ($RecordPreviousLayout) {
        Send-Step "before"
        Copy-Item (Join-Path $out "layout.aep") $previous -Force
        Write-Host "Saved previous-layout fixture"
    }
    Send-Step "setup"
    $plog = Join-Path $out "plugin.log"
    $deadline = (Get-Date).AddSeconds(45)
    do {
        $written = Test-Path $plog
        $written = $written -and (Select-String -Path $plog -Pattern 'dx2: write \(test script\)' -Quiet)
        if (-not $written) {
            $alerts = Get-AeModalWindows -ProcessId $ae.Id | Where-Object { -not $_.Title -and $_.Text -match 'no current context' }
            if ($alerts) { throw "AE blocked before the editor could commit the graph: $($alerts.Text)" }
            Start-Sleep -Milliseconds 500
        }
    } while (-not $written -and (Get-Date) -lt $deadline -and -not $ae.HasExited)
    if (-not $written) { throw "The editor did not commit the graph" }
    Send-Step "verify" 150
    function Get-EditorWindow {
        Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object Class -eq "DupliX2Editor"
    }
    if (-not (Get-EditorWindow)) { throw "The editor must still be open before closing the project" }
    Write-Host "Closing and reopening the fixture in AE PID $($ae.Id) with the editor open"
    Move-Item -LiteralPath (Join-Path $out "dump.txt") -Destination (Join-Path $out "dump-before.txt")
    Copy-Item -LiteralPath (Join-Path $out "macro3.aep") -Destination $reopen
    Send-Step "reopen" 150
    $deadline = (Get-Date).AddSeconds(10)
    while ((Get-EditorWindow) -and -not $ae.HasExited -and (Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 250
    }
    if ($ae.HasExited) { throw "AE exited after reopening the project ($($ae.ExitCode))" }
    if (Get-EditorWindow) { throw "The previous project's editor stayed open after reopening" }
    Send-Step "reopened_render" 150
    if (-not (Select-String -LiteralPath $plog -Pattern 'write \(preset Circle\): effect \d+ is no longer in the current project, dropped' -Quiet)) {
        throw "The closing project's queued preset was not dropped"
    }
    if ($CheckPreviousLayout) {
        Stop-FixtureAe
        Copy-Item -LiteralPath $previous -Destination $oldCopy
        Start-FixtureAe $oldCopy
        Send-Step "previous" 150
    }
} finally {
    Stop-FixtureAe
    Remove-Item -LiteralPath $jsx, $reopen, $oldCopy -ErrorAction SilentlyContinue
    Write-Host "Logs: $out"
    if (Test-Path (Join-Path $out "jsx.log")) { Get-Content (Join-Path $out "jsx.log") }
}

# Measure the two X and three Y positions in the PreRender dumps before and after reopening.
function Test-Grid([string]$file, [string]$time) {
    $blocks = (Get-Content -LiteralPath (Join-Path $out $file) -Raw) -split '(?m)(?=^t )'
    $stamp = [regex]::Escape($time)
    foreach ($block in $blocks) {
        if ($block -notmatch "^t $stamp layer 23 27\s+elements 6\b") { continue }
        $pos = [regex]::Matches($block, '(?m)^e \d+ \w+ pos ([-.\d]+) ([-.\d]+) ([-.\d]+) ')
        $x = @($pos | ForEach-Object { [double]$_.Groups[1].Value } | Sort-Object -Unique)
        $y = @($pos | ForEach-Object { [double]$_.Groups[2].Value } | Sort-Object -Unique)
        if ($pos.Count -eq 6 -and $x.Count -eq 2 -and $y.Count -eq 3 -and
            [Math]::Abs(($x[1] - $x[0]) - 50) -lt .0001 -and
            [Math]::Abs(($y[1] - $y[0]) - 60) -lt .0001 -and
            [Math]::Abs(($y[2] - $y[1]) - 60) -lt .0001) { return }
    }
    throw "$file did not have a frame with 6 copies, X spacing 50, and Y spacing 60"
}
Test-Grid "dump-before.txt" "0.000000"
Test-Grid "dump.txt" "0.100000"
Write-Host "PreRender before and after reopen: 6 copies, X spacing 50, Y spacing 60"
Write-Host "DX2 MACRO3 PASS"
