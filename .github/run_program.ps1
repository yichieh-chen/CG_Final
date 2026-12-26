# Runs the program itself, not only the tests of its parts. Its folder holds only what is handed in, and has
# a name that is not plain ASCII. The machine has no graphics card, so Mesa draws in software.
$ErrorActionPreference = 'Stop'

& C:\msys64\usr\bin\pacman.exe -Sy --noconfirm --needed --noprogressbar mingw-w64-ucrt-x86_64-mesa | Select-Object -Last 3
if ($LASTEXITCODE) { throw 'cannot install Mesa' }
$mesa = 'C:\msys64\ucrt64\bin'
$env:PATH = "$mesa;$env:PATH"
$env:GALLIUM_DRIVER = 'llvmpipe'

$pictures = New-Item -ItemType Directory -Force (Join-Path $env:RUNNER_TEMP 'pictures')
Add-Type -AssemblyName System.Drawing

function Test-Picture([string]$file) {
    $picture = [System.Drawing.Bitmap]::new($file)
    $colors = [System.Collections.Generic.HashSet[int]]::new()
    for ($y = 0; $y -lt $picture.Height; $y += 5) {
        for ($x = 0; $x -lt $picture.Width; $x += 5) { [void]$colors.Add($picture.GetPixel($x, $y).ToArgb()) }
    }
    $picture.Dispose()
    if ($colors.Count -lt 200) { throw "$file has only $($colors.Count) colors" }
    return $colors.Count
}

function Invoke-Program([string]$folder, [string]$name, [string]$arguments, [int]$seconds) {
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    $program = Start-Process (Join-Path $folder 'SeaTrain.exe') $arguments -WorkingDirectory $folder -PassThru `
        -RedirectStandardError "$pictures\$name.err.txt" -RedirectStandardOutput "$pictures\$name.out.txt"
    [void]$program.Handle # without it the exit code is lost
    $ended = $program.WaitForExit(1000 * $seconds)
    if (-not $ended) { $program.Kill() }
    $messages = (Get-Content "$pictures\$name.err.txt", "$pictures\$name.out.txt") -join ' | '
    if (-not $ended) { throw "$name has not ended after $seconds s. $messages" }
    if ($program.ExitCode) { throw "$name ended with code $($program.ExitCode). $messages" }
    return '{0}: {1:n1} s {2}' -f $name, $clock.Elapsed.TotalSeconds, $messages
}

Rename-Item assets assets_of_the_source # the program would take these first
try {
    foreach ($config in 'Release', 'Debug') {
        $folder = New-Item -ItemType Directory -Force (Join-Path $env:RUNNER_TEMP "海上列車 $config")
        Copy-Item "build/vs2022/$config/SeaTrain.exe" $folder
        Copy-Item -Recurse -Force "build/vs2022/$config/assets" $folder
        Copy-Item "$mesa\opengl32.dll", "$mesa\libgallium_wgl.dll" $folder

        $runs = [ordered]@{
            "$config-title" = '--title --screenshot "圖 title.png" --time 1 --size 640 360'
            "$config-play"  = '--play --screenshot "圖 play.png" --time 2 --size 640 360'
            "$config-boss"  = '--tour-shot 19 3 "圖 boss.png" --size 640 360'
        }
        foreach ($name in $runs.Keys) {
            $report = Invoke-Program $folder $name $runs[$name] 240
            $file = Join-Path $folder "圖 $($name.Split('-')[1]).png"
            $colors = Test-Picture $file
            Copy-Item $file "$pictures\$name.png"
            Write-Host "::notice title=${name}::$report, $colors colors"
        }
    }
} finally {
    Rename-Item assets_of_the_source assets
}
