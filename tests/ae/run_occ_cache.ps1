# Hidden by 3D Layers: a 3D layer's pixels changed (an effect added) -> the Fast (2D) layer is drawn again
# (tests/ae/occ_cache.jsx). b.png must equal ref.png (the scene built so), not a.png (the frame before the change).
#   pwsh tests/ae/run_occ_cache.ps1
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$py = Join-Path $root "spike\.venv\Scripts\python.exe"
& (Join-Path $PSScriptRoot "run_jsx.ps1") -Jsx tests/ae/occ_cache.jsx -Name occ_cache -Expect "^done" | Select-Object -Last 2
$d = Join-Path $root "build\test\occ_cache"
$bRef = & $py -I (Join-Path $PSScriptRoot "cmp.py") (Join-Path $d "b.png") (Join-Path $d "ref.png")
$bA = & $py -I (Join-Path $PSScriptRoot "cmp.py") (Join-Path $d "b.png") (Join-Path $d "a.png")
Write-Host "after the change vs built so: $bRef"
Write-Host "after the change vs before:   $bA"
$ok = ($bRef -match "max=(\d+)") -and ([int]$Matches[1] -le 2) -and ($bA -match "max=(\d+)") -and ([int]$Matches[1] -gt 8)
Write-Host $(if ($ok) { "OCC CACHE PASS" } else { "OCC CACHE FAIL" })
exit $(if ($ok) { 0 } else { 1 })
