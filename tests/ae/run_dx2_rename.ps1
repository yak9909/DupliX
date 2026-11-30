# DupliX 2: can a macro row show another name while expressions keep reading it as "Macro 3"? (the user, 11/30)
#   pwsh tests/ae/run_dx2_rename.ps1 [-Name "M3 - Spacing"]
# The effect tries two ways to rename Macro 3 (dx2_aegp.cpp MaybeTestRename); dx2_rename.jsx reads what AE then
# shows and whether expressions naming "Macro 3" (written before and after, and after saving and reopening) still
# read 42. This finds out what AE does; it prints the facts and passes when the user's condition holds.
param([string]$Name = "M3 - Spacing", [int]$WaitSec = 4)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_rename"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_rename.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_rename.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_TEST_RENAME = $Name
$ae = Start-AeHidden -Exe $exe -Arguments ""
Remove-Item env:DUPLIX_LOG, env:DUPLIX2_TEST_RENAME -ErrorAction SilentlyContinue
function Send-Step([string]$step, [int]$sec) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec $sec
}
try {
    $ready = $false
    for ($j = 0; $j -lt 80 -and -not $ae.HasExited; $j++) {
        Start-Sleep -Seconds 3
        if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $ready = $true; break }
    }
    if (-not $ready) { throw "AE did not finish starting" }
    Start-Sleep -Seconds 3
    Send-Step "setup" 60
    Start-Sleep -Seconds $WaitSec
    Send-Step "check" 60
    Start-Sleep -Seconds 2
    Send-Step "reopen" 90
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
Get-Content (Join-Path $out "jsx.log")
Select-String -Path (Join-Path $out "plugin.log") -Pattern "test rename" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' }
$jl = Get-Content (Join-Path $out "jsx.log") -Raw
# the user's condition: every expression naming "Macro 3" reads 42, after the rename and after reopening
$renamed = $jl -match "after row: name \[$([regex]::Escape($Name))\]"
$ok = $true
foreach ($tag in "after", "after\+new", "reopened") {
    if ($jl -notmatch "$tag S1 expr \[[^\]]*\] error \[\] value 42") { Write-Host "WRONG ($tag): S1's expression naming Macro 3"; $ok = $false }
}
if ($jl -notmatch "after\+new S4 expr \[[^\]]*\] error \[\] value 42") { Write-Host "WRONG: a new expression naming Macro 3"; $ok = $false }
Write-Host ("the row's name changed: {0}" -f $renamed)
Write-Host $(if ($ok -and $renamed) { "DX2 RENAME PASS (renamed, Macro 3 still reads)" } elseif ($ok) { "DX2 RENAME: NOT RENAMED (expressions fine)" } else { "DX2 RENAME FAIL" })
exit $(if ($ok -and $renamed) { 0 } else { 1 })
