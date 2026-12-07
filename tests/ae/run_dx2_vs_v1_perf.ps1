# DupliX (Fast (2D)) against DupliX 2 (dx2_vs_v1_perf.jsx, one project per case): per step, each plugin's commands (how many,
# the time in all; "@main" on AE's main thread, which runs the UI), DupliX 2's PreRender parts, draws, Overview and
# idle hook. The steps: build, view, and scrub (the time moved 5 times, 2 s apart). DUPLIX_PROFILE=1.
# (saveFrameToPng's time is not measured: mostly the PNG, and a frame that does not change comes from AE's cache)
#   pwsh tests/ae/run_dx2_vs_v1_perf.ps1 [-Cases v1_2000_cam,v2_2000_cam,...] [-Gpu]
param([string[]]$Cases = @("v1_2000", "v2_2000", "v2_2000_ed", "v1_2000_cam", "v2_2000_cam", "v2_2000_cam_count", "v2_2000_op",
                           "v2_2000_op_count", "v2_default"),
      [switch]$Gpu, [int]$WaitSec = 6)
$ErrorActionPreference = "Stop"
$Cases = @($Cases | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root ("build\test\dx2_vs_v1_perf" + $(if ($Gpu) { "_gpu" } else { "" }))
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_vs_v1_perf.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_vs_v1_perf.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX_PROFILE = "1"
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_vs_v1_perf_script.txt"
if (-not $Gpu) { $env:DUPLIX_FAST_CPU = "1" }
$env:DUPLIX_CACHE_SALT = [guid]::NewGuid().ToString()
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX_PROFILE, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX_FAST_CPU, env:DUPLIX_CACHE_SALT -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$wait) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    Add-Content (Join-Path $out "plugin.log") "== step $step"
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec 300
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
    foreach ($c in $Cases) {
        Send-Step "build_$c" $WaitSec   # DupliX 2: the idle hook runs the editor script meanwhile
        Send-Step "view_$c" $WaitSec
        foreach ($f in 31, 37, 43, 49, 55) { Send-Step "scrub_$($c)_$f" 2 }
    }
    Send-Step "close" 0
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log") | Where-Object { $_ -match "EXCEPTION" }
# per step: each plugin's commands, DupliX 2's PreRender parts (mean) and draws (mean)
# AE's main thread: the one the Effect Controls' events (cmd 15) and UPDATE_PARAMS_UI (cmd 14) come on
$mainTid = (Select-String -Path (Join-Path $out "plugin.log") -Pattern "prof: cmd 1[45] [\d.]+ ms t=-?\d+ thread (\d+)" | Select-Object -First 1).Matches.Groups[1].Value
Write-Host "main thread: $mainTid"
$step = ""; $agg = [ordered]@{}
function Add-To([string]$k, [double]$v) { if (-not $script:agg.Contains($k)) { $script:agg[$k] = @(0, 0.0, 0.0) }; $a = $script:agg[$k]; $a[0]++; $a[1] += $v; if ($v -gt $a[2]) { $a[2] = $v } }
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -like "== step *") { $step = $l.Substring(8) -replace '^(scrub_.*)_\d+$', '$1'; continue }
    $who = if ($l -match "\] dx2: ") { "v2" } else { "v1" }
    if ($l -match "prof: cmd (\d+) ([\d.]+) ms t=-?\d+ thread (\d+)") {
        $at = if ($Matches[3] -eq $mainTid) { "@main" } else { "" }
        Add-To "$step | $who cmd $($Matches[1])$at" ([double]$Matches[2])
    }
    elseif ($l -match "prof: idle ([\d.]+) ms, ([\d.]+) k cycles") { Add-To "$step | v2 idle" ([double]$Matches[1]); Add-To "$step | v2 idle.kcycles" ([double]$Matches[2]) }
    elseif ($l -match "prof: idle writes ([\d.]+) ms") { Add-To "$step | v2 idle.writes" ([double]$Matches[1]) }
    elseif ($l -match "prof: overview (\d+) copies: eval ([\d.]+) ms, draw ([\d.]+) ms") {
        Add-To "$step | v2 overview.eval" ([double]$Matches[2]); Add-To "$step | v2 overview.draw" ([double]$Matches[3])
    }
    elseif ($l -match "prof: overview no count: draw ([\d.]+) ms") { Add-To "$step | v2 overview.draw" ([double]$Matches[1]) }
    elseif ($l -match "prof: prerender t=\d+ copies (\d+):(.*)$") {
        Add-To "$step | v2 pre copies" ([double]$Matches[1])
        foreach ($m in [regex]::Matches($Matches[2], "([a-z+]+) ([\d.]+)")) { Add-To "$step | v2 pre.$($m.Groups[1].Value)" ([double]$m.Groups[2].Value) }
    } elseif ($l -match "dx2: render: (\d+) copies drawn.*checkout ([\d.]+) ms, draw ([\d.]+) ms") {
        Add-To "$step | v2 render.checkout" ([double]$Matches[2]); Add-To "$step | v2 render.draw" ([double]$Matches[3])
    }
}
Write-Host ("{0,-50} {1,6} {2,10} {3,9} {4,9}" -f "step | what", "calls", "total ms", "mean ms", "max ms")
foreach ($k in $agg.Keys) {
    if ($k -match "cmd (22|17|5|6|7|8|3|33|13)(@main)?$") { continue }  # the cheap and one-off commands
    $a = $agg[$k]
    Write-Host ("{0,-50} {1,6} {2,10:N1} {3,9:N2} {4,9:N2}" -f $k, $a[0], $a[1], ($a[1] / $a[0]), $a[2])
}
