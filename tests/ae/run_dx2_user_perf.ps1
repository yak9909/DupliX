# A user's project timed in AE (dx2_user_perf.jsx): a copy is opened (never the user's file: AE saves a changed project
# when it closes), and for each comp with DupliX or DupliX 2: the viewer, the time moved 5 times, 5 frames saved.
# DUPLIX_PROFILE=1: each plugin's commands, DupliX 2's PreRender parts, draws and Overview, per step.
#   pwsh tests/ae/run_dx2_user_perf.ps1 -Aep "C:\path\scene.aep" [-Gpu] [-Comps 1,2]
#   -Counts 289,900,2025: DupliX alone and DupliX 2 alone at each count (DupliX 2: the grid of the root), caches purged
#   before each frame
param([Parameter(Mandatory)][string]$Aep, [switch]$Gpu, [int[]]$Comps = @(), [int]$WaitSec = 4, [string]$Counts = "")
$countList = @($Counts -split "," | Where-Object { $_ } | ForEach-Object { [int]$_ })  # ($Counts stays a string)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root ("build\test\dx2_user_perf" + $(if ($Gpu) { "_gpu" } else { "" }))
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
$copy = Join-Path $out "user_copy.aep"
Copy-Item -LiteralPath (Resolve-Path -LiteralPath $Aep).Path $copy -Force
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
# a run just before may still be closing its AE (12/08: the next run stopped here)
for ($w = 0; $w -lt 30 -and (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue); $w++) { Start-Sleep -Seconds 1 }
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_user_perf.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_user_perf.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_USER_AEP = $copy -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX_PROFILE = "1"
if (-not $Gpu) { $env:DUPLIX_FAST_CPU = "1" }
$env:DUPLIX_CACHE_SALT = [guid]::NewGuid().ToString()
# the old core's graph in the user's project: the step "scene" puts it in the new core's code (plan G3b3 Task 4)
$env:DUPLIX2_TEST_SCRIPT = Join-Path $PSScriptRoot "dx2_user_scene_script.txt"
$env:DUPLIX2_TEST_SCRIPT_CLOSE = "1"
if ($countList.Count) { $env:DUPLIX_USER_PURGE = "1" }
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX_PROFILE, env:DUPLIX_FAST_CPU, env:DUPLIX_CACHE_SALT, env:DUPLIX_USER_PURGE, env:DUPLIX2_TEST_SCRIPT, env:DUPLIX2_TEST_SCRIPT_CLOSE -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$wait) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    # the plugin may be writing the log just then ("Stream was not readable"): tried again
    for ($r = 0; $r -lt 50; $r++) {
        try { Add-Content (Join-Path $out "plugin.log") "== step $step" -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 20 }
    }
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec 600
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
    Send-Step "open" $WaitSec
    Send-Step "scene" ($WaitSec + 4)  # the idle hook writes the new graph meanwhile
    # every DupliX 2 took the new graph before anything is measured (G3b3 final review I4); this step is for a project
    # whose DupliX 2 hold the old core's default graph (the user's Duplix2 test.aep): any other graph is replaced too
    $plog = Join-Path $out "plugin.log"
    $instances = @(Get-Content (Join-Path $out "jsx.log") | Where-Object { $_ -match "matchName DupliX2|DupliX2 enabled" }).Count
    for ($w = 0; $w -lt 30; $w++) {
        $written = @(Select-String -Path $plog -Pattern "dx2: write \(test script\)").Count
        if ($written -ge [Math]::Max(1, $instances)) { break }
        Start-Sleep -Seconds 1
    }
    Write-Host ("scene: {0} DupliX 2 instance(s), {1} new graph(s) written" -f $instances, $written)
    if ($written -lt [Math]::Max(1, $instances)) { throw "the new core's graph was not written to every DupliX 2 (step scene)" }
    $n = @(Get-Content (Join-Path $out "jsx.log") | Where-Object { $_ -match "^comp \d+ " }).Count
    $list = if ($Comps.Count) { $Comps } else { 1..$n }
    foreach ($i in $list) {
        Send-Step "view_$i" $WaitSec
        if ($countList.Count) {
            # DupliX alone, then DupliX 2 alone, at each count: frames drawn again (caches purged)
            foreach ($who in "v1", "v2") {
                Send-Step "solo_$($i)_$who" 1
                foreach ($n in $countList) {
                    Send-Step "count_$($i)_$n" 1
                    Send-Step "render_$($i)_$($who)_$n" 1
                }
            }
            continue
        }
        foreach ($f in 5, 12, 19, 26, 33) { Send-Step "scrub_$($i)_$f" 2 }
        Send-Step "render_$i" 1
    }
    Send-Step "close" 0
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
$mainTid = (Select-String -Path (Join-Path $out "plugin.log") -Pattern "prof: cmd 1[45] [\d.]+ ms t=-?\d+ thread (\d+)" | Select-Object -First 1).Matches.Groups[1].Value
Write-Host "main thread: $mainTid"
$step = ""; $agg = [ordered]@{}
function Add-To([string]$k, [double]$v) { if (-not $script:agg.Contains($k)) { $script:agg[$k] = @(0, 0.0, 0.0) }; $a = $script:agg[$k]; $a[0]++; $a[1] += $v; if ($v -gt $a[2]) { $a[2] = $v } }
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -like "== step *") { $step = $l.Substring(8) -replace '^(scrub_\d+)_\d+$', '$1'; continue }    $who = if ($l -match "\] dx2: ") { "v2" } else { "v1" }
    if ($l -match "prof: cmd (\d+) ([\d.]+) ms t=-?\d+ thread (\d+)") {
        $at = if ($Matches[3] -eq $mainTid) { "@main" } else { "" }
        Add-To "$step | $who cmd $($Matches[1])$at" ([double]$Matches[2])
    }
    elseif ($l -match "prof: idle ([\d.]+) ms") { Add-To "$step | v2 idle" ([double]$Matches[1]) }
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
Write-Host ("{0,-40} {1,6} {2,10} {3,9} {4,9}" -f "step | what", "calls", "total ms", "mean ms", "max ms")
foreach ($k in $agg.Keys) {
    if ($k -match "cmd (22|17|5|6|7|8|3|33|13)(@main)?$") { continue }
    $a = $agg[$k]
    Write-Host ("{0,-40} {1,6} {2,10:N1} {3,9:N2} {4,9:N2}" -f $k, $a[0], $a[1], ($a[1] / $a[0]), $a[2])
}
