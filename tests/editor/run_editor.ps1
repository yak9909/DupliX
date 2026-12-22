# DupliX 2 Editor on its own (build\editor\DupliX2Editor.exe), driven by an editor test script, without After Effects.
# It runs on the hidden desktop (spike/tools/ae_bg.ps1: nothing shows on the user's screen); the script's checks read
# the editor's own state and write to the log.
#   pwsh tests/editor/run_editor.ps1 [-Script tests/editor/editor_test.txt] [-Graph FILE] [-TimeoutSec 120]
#   pwsh tests/editor/run_editor.ps1 -All    every script below with its graph
param([string]$Script = (Join-Path $PSScriptRoot "editor_test.txt"), [string]$Graph = "", [int]$TimeoutSec = 120, [switch]$All)
$ErrorActionPreference = "Stop"
if ($All) {
    $runs = [ordered]@{
        "editor_test.txt" = "fields_preset_graph.txt"; "keys_test.txt" = "fields_preset_graph.txt"; "nodeops_test.txt" = "nodeops_graph.txt";
        "nodeops_reroute_test.txt" = "nodeops_reroute_graph.txt"; "link_search_test.txt" = "";
        "nodeops_each_test.txt" = "nodeops_each_graph.txt"; "vec_test.txt" = "vec_graph.txt"; "shot_test.txt" = "";
        "old_format_test.txt" = "old_format_graph.txt"; "container_test.txt" = "container_graph.txt"; "rack_test.txt" = "rack_graph.txt"; "rack2_test.txt" = "rack2_graph.txt"; "rack3_test.txt" = "rack3_graph.txt"; "rack_lanes_test.txt" = "rack_lanes_graph.txt"; "map_apply_test.txt" = "map_apply_graph.txt"; "read_menu_test.txt" = ""; "rotation_rows_test.txt" = ""; "flatten_test.txt" = "flatten_graph.txt"; "wheel_test.txt" = "rack2_graph.txt"; "layers_x_test.txt" = ""; "time_test.txt" = "time_graph.txt"; "arrange_test.txt" = ""; "expose_map_test.txt" = ""; "expand_field_test.txt" = ""; "attr_rows_test.txt" = ""
    }
    $failed = @()
    # a failing script's lines and its whole log are kept (12/15 and 12/17: one run of -All failed one script that
    # passed alone, and which line failed was lost; dev-log 6)
    $keep = Join-Path $PSScriptRoot "..\..\build\test\editor_failed"
    foreach ($s in $runs.Keys) {
        $a = @{ Script = (Join-Path $PSScriptRoot $s); TimeoutSec = 300 }
        if ($runs[$s]) { $a.Graph = Join-Path $PSScriptRoot $runs[$s] }
        $said = & $PSCommandPath @a *>&1 | ForEach-Object { "$_" }
        $ok = $LASTEXITCODE -eq 0
        Write-Host "$s : $(if ($ok) { 'PASS' } else { 'FAIL' })"
        if (-not $ok) {
            $failed += $s
            $said | Where-Object { $_ -match "FAIL|killed|dialog:" } | ForEach-Object { Write-Host "    $_" }
            New-Item -ItemType Directory -Force $keep | Out-Null
            $log = Join-Path $PSScriptRoot "..\..\build\test\editor\editor.log"
            if (Test-Path $log) { Copy-Item $log (Join-Path $keep ("{0}_{1:yyyyMMdd_HHmmss}.log" -f $s, (Get-Date))) }
        }
    }
    Write-Host $(if ($failed) { "EDITOR ALL FAIL: $($failed -join ', ')" } else { "EDITOR ALL PASS" })
    exit $(if ($failed) { 1 } else { 0 })
}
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
