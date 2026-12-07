# DupliX 2: the Effect Controls opened on DupliX 2 (the macro rows are AE's own; the Overview is the effect's).
#   pwsh tests/ae/run_dx2_ecw.ps1
# Opens the Effect Controls on a layer with DupliX 2 (dx2_ecw.jsx) and reads the plugin's log: AE asked the effect to
# draw the Overview and no title area, and an expression that names "M3" reads it. What the rows
# look like is not checked here (no screen is captured): the user looks.
param([int]$WaitSec = 6)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_ecw"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_ecw.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_ecw.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX_PROFILE = "1"  # the Overview logs whether it counted ("prof: overview ...")
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX_PROFILE -ErrorAction SilentlyContinue
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 3
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_ecw.txt") -TimeoutSec 60
    Start-Sleep -Seconds $WaitSec
    # Show Copy Count switched on and off with the Effect Controls open: the Overview is drawn again each time
    foreach ($v in 1, 0) {
        $tj = Join-Path $env:TEMP "duplix_dx2_ecw_count$v.jsx"
        Set-Content -Encoding utf8NoBOM $tj @"
(function () {
    var c = app.project.activeItem || app.project.item(1);
    c.layer("S").property("ADBE Effect Parade").property(1).property("DupliX2-0192").setValue($v);
    var f = new File("$($out -replace '\\', '/')/step_done_count$v.txt"); f.open("w"); f.writeln("ok"); f.close();
})();
"@
        Add-Content (Join-Path $out "plugin.log") "== count $v"
        $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $tj -Done (Join-Path $out "step_done_count$v.txt") -TimeoutSec 60
        Start-Sleep -Seconds 3
    }
    # closed without saving (a modified project made AE ask where to save it when it was closed: 11/30)
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
# the macro rows are AE's own (no PF_PUI_TOPIC; their names beside them: dx2_rowname.cpp, run_dx2_rownames.ps1):
# AE asks for no title area, the Overview is drawn, and where AE lets each event draw is logged
$areas = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "ui: area" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' })
$areas
$ok = $true
if (@($areas | Where-Object { $_ -match "^ui: area 1 " }).Count -gt 0) { Write-Host "WRONG: AE asked for a title area"; $ok = $false }
if (@($areas | Where-Object { $_ -match "^ui: area 2 param 1:" }).Count -eq 0) { Write-Host "WRONG: the Overview was not drawn"; $ok = $false }
# the Overview's draws after each switch: counted after "count 1", not after "count 0"
$part = ""; $draws = @{ "" = @(); "1" = @(); "0" = @() }
foreach ($l in Get-Content (Join-Path $out "plugin.log")) {
    if ($l -match "^== count (\d)") { $part = $Matches[1]; continue }
    if ($l -match "prof: overview (\d+ copies|no count)") { $draws[$part] += $Matches[1] }
}
Write-Host ("Overview draws: before [{0}], on [{1}], off [{2}]" -f ($draws[""] -join "; "), ($draws["1"] -join "; "), ($draws["0"] -join "; "))
if (@($draws[""] | Where-Object { $_ -ne "no count" }).Count -gt 0 -or $draws[""].Count -eq 0) { Write-Host "WRONG: before the switch the Overview counted or was not drawn"; $ok = $false }
if ($draws["1"].Count -eq 0 -or $draws["1"][-1] -notmatch "copies") { Write-Host "WRONG: Show Copy Count on did not draw the count"; $ok = $false }
if ($draws["0"].Count -eq 0 -or $draws["0"][-1] -ne "no count") { Write-Host "WRONG: Show Copy Count off did not draw without the count"; $ok = $false }
$jl = Get-Content (Join-Path $out "jsx.log") -Raw
if ($jl -notmatch "expression error: \[\]") { Write-Host "WRONG: the expression naming M3 has an error"; $ok = $false }
Write-Host $(if ($ok) { "DX2 ECW PASS" } else { "DX2 ECW FAIL" })
exit $(if ($ok) { 0 } else { 1 })
