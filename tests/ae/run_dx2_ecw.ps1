# DupliX 2: the Effect Controls opened on DupliX 2 (the macro rows are AE's own; the Overview is the effect's).
#   pwsh tests/ae/run_dx2_ecw.ps1
# Opens the Effect Controls on a layer with DupliX 2 (dx2_ecw.jsx) and reads the plugin's log: AE asked the effect to
# draw the Overview and no title area, and an expression that names "Macro 3" reads it. What the rows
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
# the macro rows are AE's own (no PF_PUI_TOPIC, the user 11/30 evening); the name rows under them are title areas
# (PF_PUI_TOPIC), each above its macro: AE asks for the title areas of the shown name rows only (Macro 2's = 7,
# Macro 3's = 9, Int Macro 1's = 102; Macro 1 is hidden), the Overview is still drawn, and where AE lets each event
# draw is logged
$areas = @(Select-String -Path (Join-Path $out "plugin.log") -Pattern "ui: area" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' })
$areas
$ok = $true
$titles = @($areas | Where-Object { $_ -match "^ui: area 1 param (\d+):" } | ForEach-Object { [int]($_ -replace '^ui: area 1 param (\d+):.*$', '$1') } | Sort-Object -Unique)
if (($titles -join ",") -ne "7,9,102") { Write-Host ("WRONG: title areas asked for params [{0}], expected 7,9,102" -f ($titles -join ",")); $ok = $false }
if (@($areas | Where-Object { $_ -match "^ui: area 2 param 1:" }).Count -eq 0) { Write-Host "WRONG: the Overview was not drawn"; $ok = $false }
$jl = Get-Content (Join-Path $out "jsx.log") -Raw
if ($jl -notmatch "expression error: \[\]") { Write-Host "WRONG: the expression naming Macro 3 has an error"; $ok = $false }
Write-Host $(if ($ok) { "DX2 ECW PASS" } else { "DX2 ECW FAIL" })
exit $(if ($ok) { 0 } else { 1 })
