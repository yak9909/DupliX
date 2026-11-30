# The tests' AE with few fonts (spike/tools/ae_bg.ps1 Start-AeHidden, tools/aefonts): AE started with
# DUPLIX_AE_FONTS = none (the default) knows only its own fonts; with "Yu Gothic" it knows Yu Gothic too; with "all"
# every font. Reads app.fonts in AE (fonts_probe.jsx) and the start time.
#   pwsh tests/ae/run_ae_fonts.ps1
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
. (Join-Path $root "spike\tools\ae_bg.ps1")
. (Join-Path $root "spike\tools\ae_guard.ps1")
if (Get-Process AfterFX, aerender -ErrorAction SilentlyContinue) { throw "AfterFX/aerender is already running. Close it first." }
$exe = "C:\Program Files\Adobe\Adobe After Effects 2025\Support Files\AfterFX.exe"
$out = Join-Path $root "build\test\ae_fonts"
New-Item -ItemType Directory -Force $out | Out-Null
$jsx = Join-Path $env:TEMP "duplix_fonts_probe.jsx"
Copy-Item (Join-Path $PSScriptRoot "fonts_probe.jsx") $jsx -Force
$env:DUPLIX_TEST_DIR = $out -replace '\\', '/'
$results = @{}
$was = $env:DUPLIX_AE_FONTS
foreach ($case in "none", "Yu Gothic", "all") {
    Get-ChildItem $out -File | Remove-Item -Confirm:$false
    $null = Repair-AeCrashState
    $env:DUPLIX_AE_FONTS = $case
    $t0 = Get-Date
    $ae = Start-AeHidden -Exe $exe -Arguments ""
    $env:DUPLIX_AE_FONTS = $was
    try {
        $shown = $null
        for ($j = 0; $j -lt 480 -and -not $ae.HasExited; $j++) {
            Start-Sleep -Milliseconds 250
            if (Get-AeHiddenWindows -ProcessId $ae.Id | Where-Object { $_.Visible -and $_.Class -like "AE_CApplication*" }) { $shown = Get-Date; break }
        }
        if (-not $shown) { throw "AE did not finish starting ($case)" }
        $null = Send-AeScript -Ae $ae -Exe $exe -Jsx $jsx -Done (Join-Path $out "step_done_fonts.txt") -TimeoutSec 120
    } finally {
        if (-not $ae.HasExited) { $null = Stop-AeHidden -Process $ae -TimeoutSec 20 }
        $null = Repair-AeCrashState
    }
    $lines = Get-Content (Join-Path $out "fonts.txt") -Encoding utf8
    $fams = [int](($lines | Where-Object { $_ -like "families *" }) -replace 'families ', '')
    $yu = [bool]($lines | Where-Object { $_ -match "family (Yu Gothic|游ゴシック)" })
    $meiryo = [bool]($lines | Where-Object { $_ -match "family (Meiryo|メイリオ)" })
    $arial = [bool]($lines | Where-Object { $_ -match "family Arial \|" })
    $results[$case] = [pscustomobject]@{ Start = [math]::Round(($shown - $t0).TotalSeconds, 1); Families = $fams; YuGothic = $yu; Meiryo = $meiryo; Arial = $arial }
    Write-Host ("{0}: window {1} s, {2} families, Yu Gothic {3}, Meiryo {4}, Arial {5}" -f $case, $results[$case].Start, $fams, $yu, $meiryo, $arial)
}
$ok = $true
if ($results["none"].YuGothic -or $results["none"].Meiryo -or -not $results["none"].Arial) { Write-Host "WRONG: none should have Arial only of these"; $ok = $false }
if (-not $results["Yu Gothic"].YuGothic -or $results["Yu Gothic"].Meiryo) { Write-Host "WRONG: 'Yu Gothic' should add Yu Gothic, not Meiryo"; $ok = $false }
if (-not $results["all"].Meiryo -or $results["all"].Families -le $results["Yu Gothic"].Families) { Write-Host "WRONG: all should have every font"; $ok = $false }
Write-Host $(if ($ok) { "AE FONTS PASS" } else { "AE FONTS FAIL" })
exit $(if ($ok) { 0 } else { 1 })
