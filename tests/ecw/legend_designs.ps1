# The legend's looks side by side (the user chooses one, 11/30 night): each style (DUPLIX2_LEGEND_STYLE a..d) drawn
# by ecw_preview with the default graph and with many_macros.txt (12 macros, long names), on one sheet.
#   pwsh tests/ecw/legend_designs.ps1 [-Aex dev_plugins\DupliX2.aex]
# -> build\ecw\out\legend\legend_designs.png. AE's own parts of the picture are approximations (ecw_preview.cpp).
param([string]$Aex = "dev_plugins\DupliX2.aex")
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$exe = Join-Path $root "build\ecw\ecw_preview.exe"
$aexPath = Join-Path $root $Aex
$o = Join-Path $root "build\ecw\out\legend"
New-Item -ItemType Directory -Force $o | Out-Null
foreach ($s in "a", "b", "c", "d") {
    $env:DUPLIX2_LEGEND_STYLE = $s
    $null = & $exe $aexPath (Join-Path $o "$($s)_default.png")
    $null = & $exe $aexPath (Join-Path $o "$($s)_many.png") --graph (Join-Path $PSScriptRoot "many_macros.txt")
}
$env:DUPLIX2_LEGEND_STYLE = $null
& (Join-Path $PSScriptRoot "stitch_sheet.ps1") -Dir $o -Out (Join-Path $o "legend_designs.png")
