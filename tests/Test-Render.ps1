param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [switch]$Warp
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "x64\$Configuration\ComputeShaders.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "Build $Configuration x64 first." }

$images = @()
try {
    foreach ($seconds in 0, 5) {
        $path = "obj\$Configuration\test-$seconds.png"
        $options = "--capture $path --time $seconds"
        if ($Warp) { $options += ' --warp' }
        $errorLog = Join-Path $root "obj\$Configuration\render-stderr.log"
        $process = Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList $options `
            -WindowStyle Hidden -PassThru -Wait -RedirectStandardError $errorLog
        if ($process.ExitCode -ne 0) {
            throw "Render failed ($($process.ExitCode)). $(Get-Content -LiteralPath $errorLog -Raw)"
        }

        $frame = [System.Drawing.Bitmap]::new((Join-Path $root $path))
        $images += $frame
        if ($frame.Width -ne 1280 -or $frame.Height -ne 720) { throw 'Unexpected image size.' }
        if ($frame.GetPixel(640, 360).R -lt 160 -or $frame.GetPixel(0, 0).R -gt 60) {
            throw 'Expected a bright nucleus and a dark background.'
        }
    }

    # Sample a grid so that small rounding differences cannot count as animation.
    $changed = 0
    for ($y = 0; $y -lt 720; $y += 16) {
        for ($x = 0; $x -lt 1280; $x += 16) {
            $delta = [int]$images[0].GetPixel($x, $y).B - [int]$images[1].GetPixel($x, $y).B
            if ([Math]::Abs($delta) -gt 15) { ++$changed }
        }
    }
    if ($changed -lt 180) { throw 'Too few pixels changed between frames.' }
    Write-Output "PASS ($Configuration, WARP requested = $Warp) - $changed/3600 samples changed."
}
finally {
    foreach ($frame in $images) { $frame.Dispose() }
}
