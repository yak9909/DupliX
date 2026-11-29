# DupliX 2: the macro rows' names in the Effect Controls (dx2_ui.cpp: PF_PUI_TOPIC, the title area drawn by the effect).
#   pwsh tests/ae/run_dx2_ecw.ps1
# Opens the Effect Controls on a layer with DupliX 2 (dx2_ecw.jsx) and reads the plugin's log: AE asked the effect to
# draw the title areas of the macro rows in view, and an expression that names "Macro 3" still reads it. What the rows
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
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG -ErrorAction SilentlyContinue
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
    # closed without saving (a modified project made AE ask where to save it when it was closed: 11/30)
    $cj = Join-Path $env:TEMP "duplix_close_project.jsx"
    Copy-Item (Join-Path $PSScriptRoot "close_project.jsx") $cj -Force
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $cj -Done (Join-Path $out "step_done_close.txt") -TimeoutSec 30
} finally {
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
$titles = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "ui: macro title" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' })
$titles
$ok = $titles.Count -gt 0
if (-not $ok) { Write-Host "WRONG: AE never asked for a macro row's title" }
$jl = Get-Content (Join-Path $out "jsx.log") -Raw
if ($jl -notmatch "expression error: \[\]") { Write-Host "WRONG: the expression naming Macro 3 has an error"; $ok = $false }
Write-Host $(if ($ok) { "DX2 ECW PASS" } else { "DX2 ECW FAIL" })
exit $(if ($ok) { 0 } else { 1 })
