param([string]$Dir, [string]$Out, [int]$Top = 205)
Add-Type -AssemblyName System.Drawing
$styles = @(
    @{k = "a"; t = "A: 1 line (title row)"},
    @{k = "b"; t = "B: list, 1 per line"},
    @{k = "c"; t = "C: 2 columns"},
    @{k = "d"; t = "D: chips"}
)
$states = @(@{k = "default"; t = "default graph (3 macros)"}, @{k = "many"; t = "12 macros + 2 int, long names"})
$colW = 300; $gap = 16; $head = 30; $rowHead = 26
$imgs = @{}
$rowH = @{}
foreach ($st in $states) {
    $h = 0
    foreach ($s in $styles) {
        $b = [System.Drawing.Bitmap]::FromFile((Join-Path $Dir ("{0}_{1}.png" -f $s.k, $st.k)))
        $imgs["$($s.k)_$($st.k)"] = $b
        $h = [Math]::Max($h, $b.Height - $Top)
    }
    $rowH[$st.k] = $h
}
$W = $styles.Count * ($colW + $gap) + $gap
$H = $head + ($states | ForEach-Object { $rowHead + $rowH[$_.k] + $gap } | Measure-Object -Sum).Sum
$sheet = New-Object System.Drawing.Bitmap $W, $H
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::FromArgb(18, 18, 18))
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAlias
$fb = New-Object System.Drawing.Font "Segoe UI", 13, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fn = New-Object System.Drawing.Font "Segoe UI", 12, ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
$white = [System.Drawing.Brushes]::White
$grey = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(170, 170, 170))
for ($i = 0; $i -lt $styles.Count; $i++) { $g.DrawString($styles[$i].t, $fb, $white, $gap + $i * ($colW + $gap), 8) }
$y = $head
foreach ($st in $states) {
    $g.DrawString($st.t, $fn, $grey, $gap, $y + 4)
    $y += $rowHead
    for ($i = 0; $i -lt $styles.Count; $i++) {
        $b = $imgs["$($styles[$i].k)_$($st.k)"]
        $src = New-Object System.Drawing.Rectangle 0, $Top, $b.Width, ($b.Height - $Top)
        $dst = New-Object System.Drawing.Rectangle ($gap + $i * ($colW + $gap)), $y, $b.Width, ($b.Height - $Top)
        $g.DrawImage($b, $dst, $src, [System.Drawing.GraphicsUnit]::Pixel)
    }
    $y += $rowH[$st.k] + $gap
}
$g.Dispose()
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
foreach ($b in $imgs.Values) { $b.Dispose() }
"$W x $H -> $Out"
