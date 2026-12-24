# Starts the program on the real desktop and checks placement, automatic pause and clean shutdown.
param([Parameter(Mandatory)] [string] $Executable, [Parameter(Mandatory)] [string] $Player)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class Shell {
    delegate bool Visitor(IntPtr window, IntPtr param);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visitor visitor, IntPtr param);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, Visitor visitor, IntPtr param);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr window);
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);

    public static string Foreground() { return ClassOf(GetForegroundWindow()); }

    public static void Click(int x, int y) {
        SetCursorPos(x, y);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    }

    // Drags like a hand does, in small steps.
    public static void Drag(int x, int y, int dx, int dy) {
        SetCursorPos(x, y);
        System.Threading.Thread.Sleep(100);
        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
        for (int i = 1; i <= 20; i++) {
            SetCursorPos(x + dx * i / 20, y + dy * i / 20);
            System.Threading.Thread.Sleep(20);
        }
        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    }

    // Moves the pointer without a button.
    public static void Glide(int x, int y, int toX, int toY, int steps) {
        for (int i = 0; i <= steps; i++) {
            SetCursorPos(x + (toX - x) * i / steps, y + (toY - y) * i / steps);
            System.Threading.Thread.Sleep(15);
        }
    }

    public static string ClassOf(IntPtr window) {
        var name = new StringBuilder(128);
        GetClassName(window, name, name.Capacity);
        return name.ToString();
    }

    public static System.Collections.Generic.List<IntPtr> AllOnDesktop(string wanted) {
        var found = new System.Collections.Generic.List<IntPtr>();
        EnumWindows((window, _) => {
            var name = ClassOf(window);
            if (name == "Progman" || name == "WorkerW") EnumChildWindows(window, (child, __) => {
                if (ClassOf(child) == wanted && IsWindowVisible(child)) found.Add(child);
                return true;
            }, IntPtr.Zero);
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static IntPtr FindOnDesktop(string wanted, int minimumWidth = 0) {
        IntPtr found = IntPtr.Zero;
        Visitor match = (child, _) => {
            Rect rect;
            GetWindowRect(child, out rect);
            if (ClassOf(child) == wanted && IsWindowVisible(child) && rect.Right - rect.Left >= minimumWidth) found = child;
            return found == IntPtr.Zero;
        };
        EnumWindows((window, _) => {
            var name = ClassOf(window);
            if (name == "Progman" || name == "WorkerW") EnumChildWindows(window, match, IntPtr.Zero);
            return found == IntPtr.Zero;
        }, IntPtr.Zero);
        return found;
    }
}
'@

function Measure-Cpu([System.Diagnostics.Process] $Process, [int] $Seconds) {
    $Process.Refresh(); $before = $Process.TotalProcessorTime.TotalMilliseconds
    Start-Sleep -Seconds $Seconds
    $Process.Refresh(); ($Process.TotalProcessorTime.TotalMilliseconds - $before) / $Seconds
}

$settings = Join-Path $env:LOCALAPPDATA 'WindowsCostumeTheme/settings.ini'
$process = Start-Process -FilePath $Executable -ArgumentList '--preview', '--settings' -PassThru
Start-Sleep -Seconds 8
$window = [Shell]::FindWindow('CostumeThemeSettings', [NullString]::Value)
$frame = New-Object Shell+Rect
[void][Shell]::GetWindowRect($window, [ref] $frame)
$scale = [Shell]::GetDpiForWindow($window) / 96
# Center of the switch in the fifth row, measured from the lower right corner of the window.
[Shell]::Click([int]($frame.Right - 77 * $scale), [int]($frame.Bottom - (610 - 84 - 4 * 72 - 32 + 8) * $scale))
Start-Sleep -Seconds 2
if (-not (Select-String -Path $settings -Pattern '^show_icon_button=0$' -Quiet)) { throw 'A mouse click did not change the switch' }
Write-Host 'A mouse click changes a switch'
& $Executable --quit
if (-not $process.WaitForExit(5000)) { $process.Kill(); throw 'The settings window blocks closing' }
if (-not (Select-String -Path $settings -Pattern '^display_name=.+' -Quiet)) {
    throw 'Opening the settings window changed the settings'
}
Write-Host 'Opening the settings window leaves the settings untouched'

Set-Content -Path $settings -Value 'winter=1'
(New-Object -ComObject Shell.Application).MinimizeAll()
Start-Sleep -Seconds 2
$process = Start-Process -FilePath $Executable -PassThru
$cover = $null
try {
    Start-Sleep -Seconds 12
    foreach ($name in 'CostumeThemeWallpaper', 'CostumeThemeHotspot') {
        $window = [Shell]::FindOnDesktop($name)
        if ($window -eq [IntPtr]::Zero) { throw "$name is not part of the desktop" }
        if (-not [Shell]::IsWindowVisible($window)) { throw "$name is not visible" }
        Write-Host "$name is a child of $([Shell]::ClassOf([Shell]::GetParent($window)))"
    }

    $size = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = New-Object System.Drawing.Bitmap $size.Width, $size.Height
    [System.Drawing.Graphics]::FromImage($image).CopyFromScreen(0, 0, 0, 0, $image.Size)
    $energy = 0
    for ($x = 0; $x -lt $size.Width; $x += 8) {
        for ($y = 0; $y -lt $size.Height; $y += 8) {
            $pixel = $image.GetPixel($x, $y)
            if ($pixel.G -gt 150 -and $pixel.B -gt 150 -and $pixel.R -lt 110) { $energy++ }
        }
    }
    Write-Host "Samples lit by the artwork: $energy"
    if ($energy -lt 100) { throw 'The artwork is not visible on the desktop' }

    # The click target must stay invisible, otherwise it hides the button that is drawn below it.
    $area = New-Object Shell+Rect
    [void][Shell]::GetWindowRect([Shell]::FindOnDesktop('CostumeThemeHotspot'), [ref] $area)
    $buttonLight = 0
    for ($x = $area.Left; $x -lt $area.Right; $x++) {
        for ($y = $area.Top; $y -lt $area.Bottom; $y++) {
            if ($image.GetPixel($x, $y).G -gt 120) { $buttonLight++ }
        }
    }
    Write-Host "Lit pixels of the icon button: $buttonLight"
    if ($buttonLight -lt 40) { throw 'The icon button is covered' }

    [Shell]::Click([int]($size.Width * 0.6), [int]($size.Height * 0.4))
    Start-Sleep -Seconds 2
    Write-Host "Foreground window: $([Shell]::Foreground())"
    $active = Measure-Cpu $process 10

    # A song appears as a card. Its button reaches the player, and the card can be dragged to another place.
    $log = Join-Path $env:TEMP 'player.txt'
    $song = Start-Process -FilePath $Player -ArgumentList 'assets/company.png', '40' -NoNewWindow -PassThru -RedirectStandardOutput $log
    Start-Sleep -Seconds 6
    # The test machine may show a message about its paging file, right in the way of the mouse.
    Get-Process SystemPropertiesPerformance -ErrorAction Ignore | Stop-Process -Force
    $card = [Shell]::FindOnDesktop('CostumeThemeHotspot', 100)
    if ($card -eq [IntPtr]::Zero) { throw 'The music card is not shown' }
    $before = New-Object Shell+Rect
    [void][Shell]::GetWindowRect($card, [ref] $before)
    $width = $before.Right - $before.Left
    $height = $before.Bottom - $before.Top
    [Shell]::Drag([int]($before.Left + $width * 0.7), [int]($before.Top + $height * 0.25), -150, 60)
    Start-Sleep -Seconds 2
    $after = New-Object Shell+Rect
    [void][Shell]::GetWindowRect($card, [ref] $after)
    $place = (Select-String -Path $settings -Pattern '^music_(left|top)=.*').Line -join ' '
    Write-Host "The music card moved by $($after.Left - $before.Left), $($after.Top - $before.Top): $place"
    if ([Math]::Abs($after.Left - $before.Left + 150) -gt 3 -or [Math]::Abs($after.Top - $before.Top - 60) -gt 3) {
        throw 'The music card is not where it was dropped'
    }
    if ($place -match 'music_left=2196') { throw 'The place of the music card is not saved' }
    # A press without movement. A click in the same instant as the jump of the pointer can miss a layered window.
    [Shell]::Drag([int]($after.Left + $width * 0.5), [int]($after.Top + $height * 0.867), 0, 0)
    Start-Sleep -Seconds 3
    if (-not (Select-String -Path $log -Pattern 'Pause was pressed' -Quiet)) { throw 'The card button is not working' }
    Write-Host 'The music card button reaches the player'
    $song.Kill()
    Start-Sleep -Seconds 3
    if ([Shell]::FindOnDesktop('CostumeThemeHotspot', 100) -ne [IntPtr]::Zero) { throw 'The music card is not hidden after the music' }
    [Shell]::Click([int]($size.Width * 0.6), [int]($size.Height * 0.4))

    # Snow above the taskbar rolls into a ball, which can be lifted.
    $ground = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea.Bottom - 8
    [Shell]::Glide([int]($size.Width * 0.05), $ground, [int]($size.Width * 0.30), $ground, 90)
    [Shell]::Glide([int]($size.Width * 0.30), $ground, [int]($size.Width * 0.30), $ground - 300, 10)
    Start-Sleep -Seconds 4
    $ball = $null
    for ($x = [int]($size.Width * 0.05); $x -lt $size.Width * 0.7 -and -not $ball; $x += 8) {
        [Shell]::Glide($x, $ground - 60, $x, $ground - 4, 3)
        Start-Sleep -Milliseconds 90
        $found = New-Object Shell+Rect
        foreach ($window in [Shell]::AllOnDesktop('CostumeThemeHotspot')) {
            [void][Shell]::GetWindowRect($window, [ref] $found)
            if ($found.Left -le $x -and $found.Right -ge $x -and $found.Bottom -ge $ground - 4) { $ball = $window; break }
        }
        if (-not $ball) { [Shell]::Glide($x, $ground - 4, $x, $ground - 60, 3) }
    }
    if (-not $ball) { throw 'Rolling the snow did not make a ball' }
    Write-Host "A snowball lies at $($found.Left), $($found.Top) and is $($found.Right - $found.Left) wide with its margin"
    $x = [int](($found.Left + $found.Right) / 2)
    $y = [int](($found.Top + $found.Bottom) / 2)
<<<<<<< HEAD
    Add-Content (Join-Path $env:TEMP 'dbg.txt') 'DBG MARK'
=======
    # From above, because a pointer that comes from the side rolls the ball away.
    [Shell]::Glide($x, $y - 150, $x, $y, 10)
    Start-Sleep -Milliseconds 500
>>>>>>> main
    [Shell]::Drag($x, $y, 120, -200)
    Start-Sleep -Seconds 3
    $all = Get-Content (Join-Path $env:TEMP 'dbg.txt'); $m = [array]::IndexOf($all, 'DBG MARK'); $all[($m-12)..($m+110)] | Write-Host
    Write-Host "DBG fg $([Shell]::Foreground())"
    [Shell]::Glide($x, $y - 60, $x, $y, 6)
    Start-Sleep -Milliseconds 300
    if ([Shell]::IsWindowVisible($ball)) {
        [void][Shell]::GetWindowRect($ball, [ref] $found)
        Write-Host "A snowball is still below ${x}, ${y}: $($found.Left), $($found.Top) to $($found.Right), $($found.Bottom)"
        throw 'The snowball was not carried away'
    }
    Write-Host 'The snowball was carried away'
    [Shell]::Click([int]($size.Width * 0.6), [int]($size.Height * 0.4))

    $cover = Start-Process powershell -WindowStyle Maximized -PassThru -ArgumentList '-NoProfile', '-Command', @'
Add-Type -AssemblyName System.Windows.Forms
$form = New-Object System.Windows.Forms.Form
$form.WindowState = 'Maximized'
$form.Add_Shown({ $form.Activate() })
[System.Windows.Forms.Application]::Run($form)
'@
    Start-Sleep -Seconds 8
    $paused = Measure-Cpu $process 20
    Write-Host ("Processor time per second: {0:N1} ms on the desktop, {1:N2} ms behind a window" -f $active, $paused)
    if ($active -lt 5 -or $active -lt $paused * 5) { throw 'The artwork is not animated while the desktop is in use' }
    if ($paused -gt 2) { throw 'The program keeps working while the desktop is not in use' }
}
finally {
    if ($cover) { $cover.Kill() }
    & $Executable --quit
    if (-not $process.WaitForExit(5000)) { $process.Kill(); throw 'The program did not close on request' }
}
if ([Shell]::FindOnDesktop('CostumeThemeWallpaper') -ne [IntPtr]::Zero) { throw 'A window was left behind' }
