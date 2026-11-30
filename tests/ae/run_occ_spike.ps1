# Spike (11/30): Fast (2D) copies cut by the 3D layers in front of them (DUPLIX_OCCLUDE=1), against AE's own 3D
# (3D Layers mode) of the same scene (tests/ae/occ_spike.jsx).
#   pwsh tests/ae/run_occ_spike.ps1          renders without and with occlusion; compares each Fast frame with the
#                                            3D Layers one (tests/ae/cmp.py)
#   pwsh tests/ae/run_occ_spike.ps1 -Big     1920 x 1080, 300 copies: each frame's time, Fast on the GPU (no occlusion),
#                                            on the CPU (no occlusion), and with occlusion (CPU)
param([switch]$Big)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$py = Join-Path $root "spike\.venv\Scripts\python.exe"
$cases = if ($Big) { @("gpu", "cpu", "on") } else { @("off", "on") }
foreach ($case in $cases) {
    # the AE before has finished going away
    foreach ($i in 1..60) { if (-not (Get-Process AfterFX -ErrorAction SilentlyContinue)) { break }; Start-Sleep -Milliseconds 500 }
    $env:DUPLIX_OCC_TRACE = "1"
    $env:DUPLIX_OCCLUDE = if ($case -eq "on") { "1" } else { $null }
    $env:DUPLIX_FAST_CPU = if ($case -eq "cpu") { "1" } else { $null }
    $env:DUPLIX_OCC_BIG = if ($Big) { "1" } else { $null }
    $name = "occ_" + $(if ($Big) { "big_" } else { "" }) + $case
    & (Join-Path $PSScriptRoot "run_jsx.ps1") -Jsx tests/ae/occ_spike.jsx -Name $name -Expect "^done" | Where-Object { $_ -match "frame|EXCEPTION" }
    $env:DUPLIX_OCCLUDE = $null; $env:DUPLIX_OCC_TRACE = $null; $env:DUPLIX_FAST_CPU = $null; $env:DUPLIX_OCC_BIG = $null
    $d = Join-Path $root "build\test\$name"
    Select-String -Path (Join-Path $d "plugin.log") -Pattern "occ: fast (render t|draw)" | Select-Object -First 4 | ForEach-Object { "  " + ($_.Line -replace '^.*\] ', '') }
    if (-not $Big) {
        $r = & $py -I (Join-Path $PSScriptRoot "cmp.py") (Join-Path $d "fm_occ.png") (Join-Path $d "nm_occ.png") (Join-Path $d "diff.png")
        Write-Host ("{0}: Fast vs 3D Layers: {1}" -f $case, $r)
    }
}
