# The editor scripts the AE tests give the effect (DUPLIX2_TEST_SCRIPT: tests/ae/dx2_*_script.txt), each "== seed N =="
# part read by the new core as the effect would (build/dxg6/dxg6_test.exe script). "uipreset X" (the Overview's button,
# run by the plugin itself) is checked as "preset X". Prints the parts that do not read, then AE SCRIPTS PASS / FAIL.
#   pwsh tests/ae/check_scripts.ps1
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$exe = Join-Path $root "build\dxg6\dxg6_test.exe"
if (-not (Test-Path $exe)) { throw "build dxg6 first: pwsh tools/build.ps1 -Target dxg6" }
$tmp = Join-Path ([IO.Path]::GetTempPath()) "duplix_check_scripts"
New-Item -ItemType Directory -Force $tmp | Out-Null
$failed = 0; $parts = 0
foreach ($file in Get-ChildItem $PSScriptRoot -Filter "dx2_*_script.txt") {
    $sections = [ordered]@{}
    $name = "(whole)"
    foreach ($line in Get-Content $file.FullName -Encoding utf8) {
        if ($line -match '^== seed (\d+) ==') { $name = "seed $($Matches[1])"; $sections[$name] = @(); continue }
        if (-not $sections.Contains($name)) { $sections[$name] = @() }
        $sections[$name] += ($line -replace '^uipreset ', 'preset ')
    }
    foreach ($key in $sections.Keys) {
        $body = ($sections[$key] -join "`n").Trim()
        if (-not $body -or ($sections[$key] | Where-Object { $_ -and $_ -notmatch '^\s*#' }).Count -eq 0) { continue }
        $parts++
        $s = Join-Path $tmp "script.txt"; $g = Join-Path $tmp "graph.txt"
        Set-Content -Encoding utf8NoBOM $s ($body + "`n")
        $err = & $exe script $s $g 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0) {
            $failed++
            Write-Host ("{0} {1}: {2}" -f $file.Name, $key, ($err.Trim() -split "`n" | Select-Object -Last 1))
        }
    }
}
Write-Host ("{0} parts, {1} do not read" -f $parts, $failed)
Write-Host $(if ($failed) { "AE SCRIPTS FAIL" } else { "AE SCRIPTS PASS" })
exit [int]($failed -ne 0)
