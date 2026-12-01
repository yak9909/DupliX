# The preview of DupliX2Editor.exe saved as a PNG, run on the hidden desktop (nothing shows on the user's screen).
#   pwsh tests/editor/preview_shot.ps1 -Out FILE.png [-Graph FILE (stored text or code)] [-Look "1=square", ...]
param([Parameter(Mandatory)][string]$Out, [string]$Graph = "", [string[]]$Look = @(), [int]$TimeoutSec = 60)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$exe = Join-Path $root "build\editor\DupliX2Editor.exe"
if (-not (Test-Path $exe)) { throw "build it first: pwsh tools/build.ps1 -Target editor" }
. (Join-Path $root "spike\tools\ae_bg.ps1")
$outFull = [IO.Path]::GetFullPath($Out)
$log = [IO.Path]::ChangeExtension($outFull, ".log")
if (Test-Path $log) { Remove-Item $log -Confirm:$false }
$args = "--log `"$log`" --out `"$outFull.graph.txt`" --shot `"$outFull`""
if ($Graph) { $args += " --graph `"$(Resolve-Path $Graph)`"" }
foreach ($l in ($Look | ForEach-Object { $_ -split ',' })) { if ($l.Trim()) { $args += " --look `"$($l.Trim())`"" } }  # (pwsh -File passes "a,b" as one)
$p = Start-AeHidden -Exe $exe -Arguments $args
if (-not $p.WaitForExit($TimeoutSec * 1000)) { Stop-Process -Id $p.Id -Force -Confirm:$false; throw "the editor did not end in $TimeoutSec s" }
if (Test-Path $log) { Get-Content $log | Where-Object { $_ -match "preview|does not read" } | ForEach-Object { $_ -replace '^\[[^\]]*\] dx2: ', '' } }
Write-Host ("shot: exit {0}, {1}" -f $p.ExitCode, $(if (Test-Path $outFull) { $outFull } else { "no file" }))
