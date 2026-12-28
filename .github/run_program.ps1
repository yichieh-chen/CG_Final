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

function Start-Program([string]$folder, [string]$name, [string]$arguments) {
    $program = Start-Process (Join-Path $folder 'SeaTrain.exe') $arguments -WorkingDirectory $folder -PassThru `
        -RedirectStandardError "$pictures\$name.err.txt" -RedirectStandardOutput "$pictures\$name.out.txt"
    [void]$program.Handle # without it the exit code is lost
    return $program
}

# Waits until the program ends, which it must do without an error.
function Wait-Program($program, [string]$name, [int]$seconds) {
    $ended = $program.WaitForExit(1000 * $seconds)
    if (-not $ended) { $program.Kill() }
    $messages = (Get-Content "$pictures\$name.err.txt", "$pictures\$name.out.txt") -join ' | '
    if (-not $ended) { throw "$name has not ended after $seconds s. $messages" }
    if ($program.ExitCode) { throw "$name ended with code $($program.ExitCode). $messages" }
    return $messages
}

function Invoke-Program([string]$folder, [string]$name, [string]$arguments, [int]$seconds) {
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    $messages = Wait-Program (Start-Program $folder $name $arguments) $name $seconds
    return '{0}: {1:n1} s {2}' -f $name, $clock.Elapsed.TotalSeconds, $messages
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Desktop {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] struct StickyKeys { public uint Size, Flags; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, uint message, IntPtr key, IntPtr details);
    [DllImport("user32.dll")] static extern bool SystemParametersInfo(uint action, uint size, ref StickyKeys keys, uint update);
    public static void Press(IntPtr window, int key) {
        PostMessage(window, 0x0100, new IntPtr(key), new IntPtr(1));           // WM_KEYDOWN
        PostMessage(window, 0x0101, new IntPtr(key), new IntPtr(0xC0000001L)); // WM_KEYUP
    }
    // Whether Windows asks about Sticky Keys when Shift is pressed five times.
    public static bool ShiftAsks() {
        var keys = new StickyKeys { Size = 8 };
        SystemParametersInfo(0x003A, keys.Size, ref keys, 0); // SPI_GETSTICKYKEYS
        return (keys.Flags & 4) != 0;                         // SKF_HOTKEYACTIVE
    }
}
'@

function Save-Window([IntPtr]$window, [string]$file) {
    $rect = [Desktop+Rect]::new()
    [void][Desktop]::GetWindowRect($window, [ref]$rect)
    $picture = [System.Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
    $graphics = [System.Drawing.Graphics]::FromImage($picture)
    $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $picture.Size)
    $graphics.Dispose()
    $picture.Save($file)
    $picture.Dispose()
}

# How much of a picture is quite another one, in percent.
function Compare-Pictures([string]$first, [string]$second) {
    $a = [System.Drawing.Bitmap]::new($first)
    $b = [System.Drawing.Bitmap]::new($second)
    $all = $other = 0
    for ($y = 0; $y -lt $a.Height; $y += 5) {
        for ($x = 0; $x -lt $a.Width; $x += 5) {
            $p = $a.GetPixel($x, $y)
            $q = $b.GetPixel($x, $y)
            $all++
            if ([Math]::Abs($p.R - $q.R) + [Math]::Abs($p.G - $q.G) + [Math]::Abs($p.B - $q.B) -gt 90) { $other++ }
        }
    }
    $a.Dispose()
    $b.Dispose()
    return [int](100 * $other / $all)
}

# The program as a player starts it, with its own loop, clock and keys. It goes on until somebody closes its window.
function Test-Live([string]$folder, [string]$name) {
    $asked = [Desktop]::ShiftAsks()
    $program = Start-Program $folder $name '--size 640 360'
    $before = $null
    $enter, $tab, $c = 0x0D, 0x09, 0x43
    # What to do there, how many seconds, and how much of the picture must be new. The panel stays where it is for the stickers.
    $steps = @(('title', 0, 40, 40), ('play', $enter, 20, 40), ('pause', $tab, 5, 40), ('editor', $tab, 10, 40), ('stickers', $c, 5, 25))
    $report = foreach ($step in $steps) {
        $where, $key, $seconds, $least = $step
        if ($key) { [Desktop]::Press($program.MainWindowHandle, $key) }
        if ($program.WaitForExit(1000 * $seconds)) { throw "$name has ended in ${where}: $(Wait-Program $program $name 1)" }
        $program.Refresh()
        if ($program.MainWindowHandle -eq [IntPtr]::Zero -or -not $program.Responding) { throw "$name does not respond in $where" }
        $file = "$pictures\$name-$where.png"
        Save-Window $program.MainWindowHandle $file
        $colors = Test-Picture $file
        $changed = if ($before) { Compare-Pictures $before $file } else { 100 }
        if ($changed -lt $least) { throw "$name has not gone to $where, only $changed % of the picture have changed" }
        "$where $colors colors, $changed % new"
        $before = $file
    }
    $inFront = [Desktop]::GetForegroundWindow() -eq $program.MainWindowHandle
    $asks = [Desktop]::ShiftAsks()
    if ($inFront -and $asks) { throw "$name lets Windows ask about Sticky Keys" }
    [void]$program.CloseMainWindow()
    [void](Wait-Program $program $name 30)
    if ([Desktop]::ShiftAsks() -ne $asked) { throw "$name has changed the settings of Sticky Keys" }
    return "$($report -join '; '); in front: $inFront; Shift asks: $asked, with the program $asks"
}

# A sticker on the locomotive, made of a picture of the player. The names of both files are not plain ASCII.
function Add-Sticker([string]$folder) {
    $own = New-Item -ItemType Directory -Force "$folder\my_stickers"
    $picture = [System.Drawing.Bitmap]::new(64, 64)
    $graphics = [System.Drawing.Graphics]::FromImage($picture)
    $graphics.Clear([System.Drawing.Color]::Lime)
    $graphics.Dispose()
    $picture.Save("$own\我的貼紙.png")
    $picture.Dispose()
    # The car, the middle, the normal, up, the size and the picture, as in stickers::save.
    Set-Content "$folder\貼紙.txt" '0 2.6 3.9 -2.9 1 0 0 0 1 0 5 我的貼紙.png' -Encoding utf8NoBOM
}

# As with a double click on the file.
function Test-Benchmark([string]$folder) {
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    & cmd.exe /c "$folder\benchmark.bat" --frames 1 --size 320 180 *> "$pictures\benchmark.log"
    if ($LASTEXITCODE) { throw "the benchmark ended with code $LASTEXITCODE. $(Get-Content "$pictures\benchmark.log" -Tail 5)" }
    $report = Get-Content "$folder\benchmark.txt"
    Copy-Item "$folder\benchmark.txt" $pictures
    return '{0:n1} s, {1} lines, {2}' -f $clock.Elapsed.TotalSeconds, $report.Count, $report[-1]
}

Rename-Item assets assets_of_the_source # the program would take these first
try {
    foreach ($config in 'Release', 'Debug') {
        $folder = New-Item -ItemType Directory -Force (Join-Path $env:RUNNER_TEMP "海上列車 $config")
        Copy-Item "build/vs2022/$config/SeaTrain.exe", "build/vs2022/$config/benchmark.bat" $folder
        Copy-Item -Recurse -Force "build/vs2022/$config/assets" $folder
        Copy-Item "$mesa\opengl32.dll", "$mesa\libgallium_wgl.dll" $folder
        Add-Sticker $folder

        $runs = [ordered]@{
            "$config-title"    = '--title --screenshot "圖 title.png" --time 1 --size 640 360'
            "$config-play"     = '--play --screenshot "圖 play.png" --time 2 --size 640 360'
            "$config-boss"     = '--tour-shot 20 3 "圖 boss.png" --size 640 360'
            "$config-train"    = '--decorate --screenshot "圖 train.png" --time 0 --size 640 360'
            "$config-stickers" = '--decorate --stickers "貼紙.txt" --screenshot "圖 stickers.png" --time 0 --size 640 360'
        }
        foreach ($name in $runs.Keys) {
            $report = Invoke-Program $folder $name $runs[$name] 240
            $file = Join-Path $folder "圖 $($name.Split('-')[1]).png"
            $colors = Test-Picture $file
            Copy-Item $file "$pictures\$name.png"
            Write-Host "::notice title=${name}::$report, $colors colors"
        }
        $covered = Compare-Pictures "$pictures\$config-train.png" "$pictures\$config-stickers.png"
        if ($covered -lt 1) { throw "$config shows no sticker" }
        if ($config -eq 'Release') {
            Write-Host "::notice title=$config-live::$(Test-Live $folder "$config-live")"
            Write-Host "::notice title=$config-benchmark::$(Test-Benchmark $folder)"
        }
    }
} finally {
    Rename-Item assets_of_the_source assets
}
