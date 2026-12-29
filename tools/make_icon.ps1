# Draw the icon of NetStunts: assets/icon/netstunts.ico for the programs of
# Windows, and assets/icon/netstunts.png for the window and the page.
# A car jumps out of a globe, and the road of a loop goes around it. The small
# sizes have fewer and thicker lines. Nothing comes from the original Stunts.
# Usage: powershell -ExecutionPolicy Bypass -File tools\make_icon.ps1
Add-Type -AssemblyName System.Drawing
$folder = Join-Path (Split-Path $PSScriptRoot) 'assets\icon'
$scale = 4
$dark = [Drawing.Color]::FromArgb(10, 14, 34)

function Get-Color($red, $green, $blue, $alpha = 255) {
	return [Drawing.Color]::FromArgb($alpha, $red, $green, $blue)
}

function New-Pen($color, $width) {
	$pen = New-Object Drawing.Pen ([Drawing.Color]$color), ([single]$width)
	$pen.StartCap = $pen.EndCap = $pen.LineJoin = 'Round'
	return $pen
}

function New-Shape($numbers, $tension = 0) {
	$points = New-Object 'Drawing.PointF[]' ($numbers.Count / 2)
	for ($index = 0; $index -lt $points.Count; $index++) {
		$points[$index] = New-Object Drawing.PointF $numbers[2 * $index], $numbers[2 * $index + 1]
	}
	$path = New-Object Drawing.Drawing2D.GraphicsPath
	if ($tension -gt 0) {
		$path.AddClosedCurve($points, $tension)
	} else {
		$path.AddPolygon($points)
	}
	return $path
}

function Add-Fill($g, $color, $path) {
	$brush = New-Object Drawing.SolidBrush ([Drawing.Color]$color)
	$g.FillPath($brush, $path)
	$brush.Dispose()
}

function Add-Disc($g, $color, $x, $y, $radius) {
	$brush = New-Object Drawing.SolidBrush ([Drawing.Color]$color)
	$side = [single](2 * $radius)
	$g.FillEllipse($brush, [single]($x - $radius), [single]($y - $radius), $side, $side)
	$brush.Dispose()
}

function Add-Globe($g, $small) {
	$path = New-Object Drawing.Drawing2D.GraphicsPath
	$path.AddEllipse(24, 24, 208, 208)
	$fill = New-Object Drawing.Drawing2D.PathGradientBrush $path
	$fill.CenterPoint = New-Object Drawing.PointF 100, 78
	$fill.CenterColor = Get-Color 40 190 255
	$fill.SurroundColors = @((Get-Color 16 48 160))
	$g.FillPath($fill, $path)
	$pen = New-Pen (Get-Color 170 240 255 190) $(if ($small) { 9 } else { 4 })
	$g.DrawLine($pen, 128, 28, 128, 228)
	$g.DrawLine($pen, 28, 128, 228, 128)
	$g.DrawEllipse($pen, 78, 28, 100, 200)
	if (-not $small) {
		foreach ($height in -54, 54) {
			$half = [math]::Sqrt(102 * 102 - $height * $height)
			$y = [single](128 + $height)
			$g.DrawLine($pen, [single](128 - $half), $y, [single](128 + $half), $y)
		}
	}
}

function Add-Road($g, $small) {
	$g.DrawEllipse((New-Pen $dark 32), 18, 18, 220, 220)
	$g.DrawEllipse((New-Pen (Get-Color 255 255 255) 26), 18, 18, 220, 220)
	$width = if ($small) { 18 } else { 20 }
	$g.DrawEllipse((New-Pen (Get-Color 62 66 82) $width), 18, 18, 220, 220)
	$line = New-Object Drawing.Pen (Get-Color 255 214 40), ([single]$(if ($small) { 8 } else { 5 }))
	$count = if ($small) { 8 } else { 18 }
	for ($index = 0; $index -lt $count; $index++) {
		$start = [single](360 / $count * $index)
		$g.DrawArc($line, 18, 18, 220, 220, $start, [single](200 / $count))
	}
}

function Add-Signal($g, $small) {
	$radii = if ($small) { 34, 66 } else { 26, 48, 70 }
	foreach ($layer in 0, 1) {
		$color = if ($layer) { Get-Color 120 255 90 } else { $dark }
		$width = $(if ($small) { 14 } else { 10 }) + $(if ($layer) { 0 } else { 9 })
		foreach ($radius in $radii) {
			$g.DrawArc((New-Pen $color $width), [single](118 - $radius), [single](112 - $radius),
				[single](2 * $radius), [single](2 * $radius), 228, 84)
		}
	}
}

function Add-Car($g, $small) {
	$state = $g.Save()
	$g.TranslateTransform(136, 164)
	$g.RotateTransform(-17)
	$size = if ($small) { 1.16 } else { 1.03 }
	$g.ScaleTransform($size, $size)
	$g.TranslateTransform(-100, -24)

	# The fire of the exhaust
	Add-Fill $g $dark (New-Shape (12, 14, -20, 12, -8, 22, -38, 28, -10, 35, -24, 45, 12, 44))
	$flame = New-Shape (12, 18, -10, 17, 0, 24, -26, 28, -2, 33, -12, 40, 12, 40)
	Add-Fill $g (Get-Color 255 120 20) $flame
	Add-Fill $g (Get-Color 255 226 70) (New-Shape (12, 22, 0, 24, -10, 28, 0, 32, 12, 36))

	$body = New-Shape (4, 46, 2, 20, 34, 14, 72, -8, 112, -9, 148, 13, 190, 26, 204, 38,
		202, 48, 100, 50) 0.12
	$wing = New-Shape (-6, -6, 32, -4, 32, 4, 24, 4, 26, 18, 14, 18, 12, 4, -6, 4)
	foreach ($shape in $body, $wing) { $g.DrawPath((New-Pen $dark 13), $shape) }
	foreach ($x in 44, 160) { Add-Disc $g $dark $x 46 25 }
	Add-Fill $g (Get-Color 176 8 24) $wing
	$paint = New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.PointF 0, -12), `
		(New-Object Drawing.PointF 0, 52), (Get-Color 255 74 58), (Get-Color 196 8 28)
	$g.FillPath($paint, $body)

	# Windows, the line of the side, and the lights
	Add-Fill $g (Get-Color 18 28 62) (New-Shape (52, 14, 76, -3, 110, -4, 138, 14))
	Add-Fill $g (Get-Color 130 220 255) (New-Shape (98, 12, 98, -1, 109, -1, 130, 12))
	if (-not $small) {
		Add-Fill $g (Get-Color 130 220 255) (New-Shape (60, 12, 77, 0, 90, 0, 90, 12))
		$g.DrawLine((New-Pen (Get-Color 255 255 255 220) 4), 70, 27, 134, 27)
		Add-Fill $g (Get-Color 24 20 34) (New-Shape (70, 34, 90, 34, 84, 43, 66, 43))
	}
	Add-Fill $g (Get-Color 255 240 120) (New-Shape (172, 23, 188, 28, 197, 35, 180, 33))

	foreach ($x in 44, 160) {
		Add-Disc $g (Get-Color 26 26 36) $x 46 19
		Add-Disc $g (Get-Color 226 232 244) $x 46 11
		if (-not $small) { Add-Disc $g (Get-Color 90 96 116) $x 46 4 }
	}
	$g.Restore($state)
}

function New-Picture($size) {
	$small = $size -le 32
	$large = New-Object Drawing.Bitmap (256 * $scale), (256 * $scale)
	$g = [Drawing.Graphics]::FromImage($large)
	$g.SmoothingMode = 'AntiAlias'
	$g.ScaleTransform($scale, $scale)
	Add-Globe $g $small
	Add-Road $g $small
	Add-Signal $g $small
	Add-Car $g $small
	$g.Dispose()

	# Halve it until it is close: a single step would skip points.
	$picture = $large
	while ($picture.Width -gt $size) {
		$width = [math]::Max($size, [int]($picture.Width / 2))
		$next = New-Object Drawing.Bitmap $width, $width
		$g = [Drawing.Graphics]::FromImage($next)
		$g.InterpolationMode = 'HighQualityBicubic'
		$g.PixelOffsetMode = 'HighQuality'
		$edges = New-Object Drawing.Imaging.ImageAttributes
		$edges.SetWrapMode('TileFlipXY')
		$area = New-Object Drawing.Rectangle 0, 0, $width, $width
		$g.DrawImage($picture, $area, 0, 0, $picture.Width, $picture.Width, 'Pixel', $edges)
		$g.Dispose()
		$picture.Dispose()
		$picture = $next
	}
	return $picture
}

[void](New-Item -ItemType Directory -Force $folder)
$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$images = @()
foreach ($size in $sizes) {
	$picture = New-Picture $size
	$stream = New-Object IO.MemoryStream
	$picture.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
	$images += , $stream.ToArray()
	$picture.Dispose()
}
[IO.File]::WriteAllBytes((Join-Path $folder 'netstunts.png'), $images[-1])

$file = New-Object IO.MemoryStream
$writer = New-Object IO.BinaryWriter $file
foreach ($value in 0, 1, $sizes.Count) { $writer.Write([uint16]$value) }
$offset = 6 + 16 * $sizes.Count
for ($index = 0; $index -lt $sizes.Count; $index++) {
	$side = [byte]($sizes[$index] % 256)
	$writer.Write([byte[]]($side, $side, 0, 0))
	$writer.Write([uint16]1)
	$writer.Write([uint16]32)
	$writer.Write([uint32]$images[$index].Length)
	$writer.Write([uint32]$offset)
	$offset += $images[$index].Length
}
foreach ($image in $images) { $writer.Write([byte[]]$image) }
[IO.File]::WriteAllBytes((Join-Path $folder 'netstunts.ico'), $file.ToArray())
