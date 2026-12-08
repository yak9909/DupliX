# DupliX 2: the macros' names on their rows in the Effect Controls (dx2_rowname.cpp), next to other effects.
#   pwsh tests/ae/run_dx2_rownames.ps1
# dx2_rownames.jsx puts two DupliX 2 (the second with the Circle preset: other macro names) between Fill, Slider
# Control and Transform, renames, moves, deletes and undoes. The oracle is what AE lays out (DUPLIX2_TEXT_PROBE=1:
# DirectWrite's CreateTextLayout, logged) and what the hook gave each instance's rows (no screen is captured):
#   - the hook went in; each instance's rows got its own names
#   - no other text was changed ("M<N> <name>" only where the hook made it; Slider Control's "Slider" /
#     "スライダー" (AE's language) is as AE names it)
#   - the name after "M2 " is drawn apart, dimmer (the drawing call: "drew [M2 ] then [Spacing]", a lower alpha)
#   - expressions naming "M3" on both instances read their values, before and after the edits
#   - after the edits, A's graph changes with the panel open (Circle): its rows are drawn again with the new names
# DupliX (1) is on the layer too.
param([int]$WaitSec = 5)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$out = Join-Path $root "build\test\dx2_rownames"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$null = Repair-AeCrashState
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$jsx = Join-Path $env:TEMP "duplix_dx2_rownames.jsx"
Copy-Item (Join-Path $PSScriptRoot "dx2_rownames.jsx") $jsx -Force
$script = Join-Path $out "preset_script.txt"
Set-Content -Encoding utf8NoBOM $script "== seed 5 ==`nuipreset Circle`n== seed 6 ==`nuipreset Circle"
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$env:DUPLIX_LOG = Join-Path $out "plugin.log"
$env:DUPLIX2_TEXT_PROBE = "1"
$env:DUPLIX2_TEST_SCRIPT = $script
$ae = Start-AeHidden -Exe $exe -Arguments ""
$env:DUPLIX_LOG = $null; $env:DUPLIX2_TEXT_PROBE = $null; $env:DUPLIX2_TEST_SCRIPT = $null
function Send-Step([string]$step, [int]$sec) {
    Set-Content -Encoding utf8NoBOM (Join-Path $out "step.txt") $step
    $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_$step.txt") -TimeoutSec $sec
}
$alive = $false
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
    Start-Sleep -Seconds $WaitSec
    Send-Step "edit" 60
    Start-Sleep -Seconds $WaitSec
    Send-Step "top" 60
    Start-Sleep -Seconds $WaitSec
    Send-Step "rename" 60
    Start-Sleep -Seconds ($WaitSec + 3)  # the preset is written 1.5 s later, when AE is idle
    Send-Step "final" 60
    $alive = -not $ae.HasExited
} finally {
    foreach ($d in Get-AeHiddenDialogs) { Write-Host ("dialog: {0} [{1}] {2}" -f $d.Process, $d.Title, $d.Text) }
    if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
    $null = Repair-AeCrashState
}
$jl = Get-Content (Join-Path $out "jsx.log") -Raw
$jl
$plog = Join-Path $out "plugin.log"
$installed = @(Select-String -Path $plog -Pattern "row names: (installed|AfterFXLib|no )" | ForEach-Object { $_.Line -replace '^.*dx2: ', '' })
$rows = @(Select-String -Path $plog -Pattern "row names: effect" | ForEach-Object { $_.Line -replace '^.*dx2: row names: ', '' })
$texts = @(Select-String -Path $plog -Pattern "text probe: DWrite CreateTextLayout \[" | ForEach-Object { ($_.Line -replace '^.*CreateTextLayout \[', '') -replace '\] \(thread \d+\)$', '' })
$installed; $rows
$drew = @(Select-String -Path $plog -Pattern "row names: drew" | ForEach-Object { $_.Line -replace '^.*dx2: row names: ', '' })
$drew
$ok = $true
if (-not ($installed -match "installed in 16 of 16")) { Write-Host "WRONG: the hook is not in"; $ok = $false }
$effects = @($rows | ForEach-Object { ($_ -split ' ')[1] } | Sort-Object -Unique)
if ($effects.Count -lt 2) { Write-Host ("WRONG: rows of {0} instance(s) got names, expected 2" -f $effects.Count); $ok = $false }
if (-not ($rows -match "\[M2 Spacing\]")) { Write-Host "WRONG: the default graph's M2 is not 'Spacing'"; $ok = $false }
$perEffect = @($effects | ForEach-Object { $e = $_; (@($rows | Where-Object { $_ -match [regex]::Escape($e) }) | ForEach-Object { $_ -replace '^effect \S+ ', '' } | Sort-Object) -join '|' } | Sort-Object -Unique)
if ($perEffect.Count -lt 2) { Write-Host "WRONG: both instances' rows got the same names (the second has the Circle preset)"; $ok = $false }
# A's graph changed with the panel open (after the edits): the rows that said Spacing were drawn again as Radius
$renamed = @($effects | Where-Object {
        $e = [regex]::Escape($_)
        $mine = @($rows | Where-Object { $_ -match $e })
        $s = [array]::IndexOf($mine, ($mine | Where-Object { $_ -match "\[M2 Spacing\]" } | Select-Object -First 1))
        $r = [array]::IndexOf($mine, ($mine | Where-Object { $_ -match "\[M2 Radius\]" } | Select-Object -Last 1))
        $s -ge 0 -and $r -gt $s
    })
if (-not ($drew -match "^drew \[M2 \] then \[Spacing\] at \+[\d.]+ px, alpha 1\.00 -> 0\.50")) { Write-Host "WRONG: M2's name was not drawn apart and dimmer"; $ok = $false }
if (-not $renamed.Count) { Write-Host "WRONG: after A's graph changed (panel open), its rows were not drawn with the new names"; $ok = $false }
$made = @($rows | ForEach-Object { $_ -replace '^effect \S+ \[(.*)\]$', '$1' })
$bad = @($texts | Where-Object { $_ -match "^[MI]\d+ \S" -and $made -notcontains $_ })
if ($bad.Count) { Write-Host ("WRONG: other texts changed: {0}" -f ($bad -join " / ")); $ok = $false }
if (-not ($texts -contains "Slider" -or $texts -contains "スライダー")) { Write-Host "WRONG: Slider Control's row is not drawn as AE names it"; $ok = $false }
foreach ($tag in "check", "final") {
    foreach ($n in "A", "B2") {
        if ($jl -notmatch "$tag $n expr error \[\] value") { Write-Host "WRONG ($tag): the expression naming M3 on $n"; $ok = $false }
    }
}
if ($jl -notmatch "done") { Write-Host "WRONG: the steps did not finish"; $ok = $false }
if (-not $alive) { Write-Host "WRONG: AE ended"; $ok = $false }
Write-Host $(if ($ok) { "DX2 ROWNAMES PASS" } else { "DX2 ROWNAMES FAIL" })
exit $(if ($ok) { 0 } else { 1 })
