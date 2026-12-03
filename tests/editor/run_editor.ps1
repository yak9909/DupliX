# DupliX 2 Editor on its own (build\editor\DupliX2Editor.exe), driven by an editor test script, without After Effects.
# It runs on the hidden desktop (spike/tools/ae_bg.ps1: nothing shows on the user's screen); the script's checks read
# the editor's own state and write to the log.
#   pwsh tests/editor/run_editor.ps1 [-Script tests/editor/editor_test.txt] [-Graph FILE] [-TimeoutSec 120]
param([string]$Script = (Join-Path $PSScriptRoot "editor_test.txt"), [string]$Graph = "", [int]$TimeoutSec = 120)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$exe = Join-Path $root "build\editor\DupliX2Editor.exe"
if (-not (Test-Path $exe)) { throw "build it first: pwsh tools/build.ps1 -Target editor" }
$out = Join-Path $root "build\test\editor"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Confirm:$false
. (Join-Path $root "spike\tools\ae_bg.ps1")
$log = Join-Path $out "editor.log"
$args = "--log `"$log`" --out `"$(Join-Path $out 'graph.txt')`" --test `"$(Resolve-Path $Script)`""
if (-not $Graph -and (Split-Path $Script -Leaf) -eq "link_search_test.txt") {
    $Graph = Join-Path $PSScriptRoot "nodeops_reroute_graph.txt"
}
if ($Graph) { $args += " --graph `"$(Resolve-Path $Graph)`"" }
$p = Start-AeHidden -Exe $exe -Arguments $args -WorkingDirectory $root
if (-not $p.WaitForExit($TimeoutSec * 1000)) {
    Stop-Process -Id $p.Id -Force -Confirm:$false
    Write-Host "the editor did not end in $TimeoutSec s: killed"
}
foreach ($d in Get-AeHiddenDialogs | Where-Object { $_.Pid -eq $p.Id }) { Write-Host ("dialog: [{0}] {1}" -f $d.Title, $d.Text) }
$lines = if (Test-Path $log) { Get-Content $log } else { @() }
$lines | Where-Object { $_ -match "editor test|EDITOR TEST|refused" } | ForEach-Object { $_ -replace '^\[[^\]]*\] dx2: ', '' }
$pass = [bool]($lines | Where-Object { $_ -match "EDITOR TEST PASS" })
Write-Host $(if ($pass) { "EDITOR PASS" } else { "EDITOR FAIL (exit $($p.ExitCode))" })
exit $(if ($pass) { 0 } else { 1 })
