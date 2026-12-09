# Runs game\runblack.exe for a few seconds with the port's log, closes it and prints what happened.
# Usage: powershell -File tools/run_test.ps1 [-Seconds 20] [-Shots 5] [-Keys "8:ENTER 12:ESC"] [-Level 2] [-Set display.mode=window]
#   -Shots n       saves a screenshot of the screen every n seconds in scratch\shots
#   -Keys          "second:key[+ms] ..." keys (scan codes in the foreground, window messages in the background): ESC ENTER SPACE UP DOWN LEFT
#                  RIGHT CTRL ALT SHIFT TAB F1..F10 A..Z 0..9; +ms holds the key that long (default 120);
#                  KEY~KEY presses them together (ALT~F4); CLOSE sends WM_CLOSE to the window (the close button);
#                  CLICK@x,y moves the mouse to screen pixel x,y and clicks the left button
#   -Level n       log level of the run (default 2: everything, with window messages and the focus)
#   -Frames n      saves the picture the game shows every n seconds (from the renderer) in scratch\frames as png
#   -Set           "section.key=value ..." written to BlackAndWhiteRevived.ini before the start (it stays: set it back)
param([string]$Set = "", [int]$Seconds = 20, [int]$Shots = 0, [string]$Keys = "", [int]$Level = 2, [double]$Frames = 0, [switch]$Foreground)
# By default the test runs in the background, for a PC someone is using (BWR_TEST_BACKGROUND=1, wrapper\src\background.c):
# a framed window that is never activated, behind the others, no sound, no pointer moves; keys go to the window as
# messages (CLICK is skipped). -Foreground: the game as a player gets it (ask first); -Shots needs it.
if (-not $Foreground -and $Shots) { Write-Output "-Shots needs -Foreground"; exit 1 }
$env:BWR_TEST_BACKGROUND = $(if ($Foreground) { "0" } else { "1" })

$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root "game"
$exe = Join-Path $game "runblack.exe"
$ini = Join-Path $game "BlackAndWhiteRevived.ini"
$log = Join-Path $game "BlackAndWhiteRevived.log"
$env:BWR_LOG_LEVEL = $Level
if ($Set) {
    Add-Type -Namespace W -Name P -MemberDefinition '[DllImport("kernel32.dll")] public static extern bool WritePrivateProfileString(string s, string k, string v, string f);'
    foreach ($kv in ($Set -split " " | Where-Object { $_ })) {
        $k, $v = $kv -split "=", 2
        $sec, $key = $k -split "\.", 2
        [W.P]::WritePrivateProfileString($sec, $key, $v, $ini) | Out-Null
    }
}
$shotDir = Join-Path $root "scratch\shots"
if ($Shots) { Remove-Item $shotDir -Recurse -ErrorAction SilentlyContinue; New-Item -ItemType Directory $shotDir | Out-Null }
Remove-Item $log -ErrorAction SilentlyContinue
if (Get-Process runblack -ErrorAction SilentlyContinue) { Write-Output "runblack.exe is already running: not starting a test"; exit 1 }

$frameDir = Join-Path $root "scratch\frames"
if ($Frames) {
    Remove-Item $frameDir -Recurse -ErrorAction SilentlyContinue; New-Item -ItemType Directory $frameDir | Out-Null
    $env:BWR_FRAMES = $Frames; $env:BWR_FRAMES_DIR = $frameDir
}
$p = $null
try {
$t0 = Get-Date
$p = Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -PassThru
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Namespace W -Name Cap -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
public struct RECT { public int Left, Top, Right, Bottom; }
'@
# Saves the game window (also when other windows cover it), else the whole screen.
function Save-Shot($name) {
    $p.Refresh()
    $h = $p.MainWindowHandle
    $r = New-Object W.Cap+RECT
    if ($h -ne [IntPtr]::Zero -and [W.Cap]::GetWindowRect($h, [ref]$r) -and $r.Right -gt $r.Left) {
        $bmp = New-Object System.Drawing.Bitmap ($r.Right - $r.Left), ($r.Bottom - $r.Top)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $dc = $g.GetHdc()
        [W.Cap]::PrintWindow($h, $dc, 2) | Out-Null
        $g.ReleaseHdc($dc)
    } else {
        $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
        $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($b.Left, $b.Top, 0, 0, $bmp.Size)
    }
    $bmp.Save((Join-Path $shotDir $name), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Threading;
public static class ScanKeys {
    [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort vk, scan; public uint flags, time; public IntPtr extra; }
    // type, then the union (sized by MOUSEINPUT): 28 bytes on x86, 40 on x64
    [StructLayout(LayoutKind.Sequential)] struct INPUT { public uint type; public KEYBDINPUT ki; public long pad; }
    [DllImport("user32.dll")] static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutA(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr r);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr h);
    // Windows gives the foreground only to the process that had the last input: an Alt tap first.
    public static void Focus(IntPtr h) {
        if (h == IntPtr.Zero || GetForegroundWindow() == h) return;
        Send(0x38, false); Send(0x38, true);
        SetForegroundWindow(h);
    }
    public static void Close(IntPtr h) { IntPtr r; SendMessageTimeoutA(h, 0x10, IntPtr.Zero, IntPtr.Zero, 0, 5000, out r); }
    static void Send(int code, bool up) {
        var i = new INPUT { type = 1 };
        i.ki.scan = (ushort)(code & 0xff);
        i.ki.flags = 8u | (up ? 2u : 0u) | ((code & 0xe000) != 0 ? 1u : 0u);
        SendInput(1, new[] { i }, Marshal.SizeOf(typeof(INPUT)));
    }
    [StructLayout(LayoutKind.Sequential)] struct MOUSEINPUT { public int dx, dy; public uint data, flags, time; public IntPtr extra; }
    [StructLayout(LayoutKind.Sequential)] struct MINPUT { public uint type; public MOUSEINPUT mi; }
    [DllImport("user32.dll", EntryPoint = "SendInput")] static extern uint SendMouse(uint n, MINPUT[] inputs, int size);
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int i);
    static void Mouse(uint flags, int dx, int dy) {
        var i = new MINPUT { type = 0 };
        i.mi.dx = dx; i.mi.dy = dy; i.mi.flags = flags;
        SendMouse(1, new[] { i }, Marshal.SizeOf(typeof(MINPUT)));
    }
    // Moves the mouse to screen pixel (x, y) of the primary monitor, nudges it (games reading relative motion
    // see it), then clicks the left button.
    public static void Click(int x, int y) {
        int w = GetSystemMetrics(0), h = GetSystemMetrics(1);
        Mouse(0x8001, x * 65535 / (w - 1), y * 65535 / (h - 1));
        Thread.Sleep(50);
        Mouse(1, 1, 0); Thread.Sleep(30); Mouse(1, -1, 0); Thread.Sleep(100);
        Mouse(2, 0, 0); Thread.Sleep(120); Mouse(4, 0, 0);
    }
    [DllImport("user32.dll")] static extern bool PostMessageA(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern uint MapVirtualKeyA(uint code, uint type);
    // Background: the key as the window's WM_KEYDOWN / WM_KEYUP, no focus needed.
    static void PostKey(IntPtr h, int code, bool up) {
        bool ext = (code & 0xe000) != 0;
        uint vk = MapVirtualKeyA((uint)(ext ? 0xe000 | (code & 0xff) : code), 3);
        uint l = 1u | ((uint)(code & 0xff) << 16) | (ext ? 1u << 24 : 0u) | (up ? 0xC0000000u : 0u);
        PostMessageA(h, up ? 0x101u : 0x100u, (IntPtr)vk, (IntPtr)unchecked((int)l));
    }
    public static void PostPress(IntPtr h, int[] codes, int ms) {
        foreach (var c in codes) PostKey(h, c, false);
        Thread.Sleep(ms);
        for (int k = codes.Length - 1; k >= 0; k--) PostKey(h, codes[k], true);
    }
    public static void Press(int[] codes, int ms) {
        foreach (var c in codes) Send(c, false);
        Thread.Sleep(ms);
        for (int k = codes.Length - 1; k >= 0; k--) Send(codes[k], true);
    }
}
"@
$scan = @{ ESC = 0x01; ENTER = 0x1C; SPACE = 0x39; UP = 0xE048; DOWN = 0xE050; LEFT = 0xE04B; RIGHT = 0xE04D;
           CTRL = 0x1D; ALT = 0x38; SHIFT = 0x2A; TAB = 0x0F; F1 = 0x3B; F2 = 0x3C; F3 = 0x3D; F4 = 0x3E; F5 = 0x3F;
           F6 = 0x40; F7 = 0x41; F8 = 0x42; F9 = 0x43; F10 = 0x44 }
$row = @{ "1234567890" = 0x02; "QWERTYUIOP" = 0x10; "ASDFGHJKL" = 0x1E; "ZXCVBNM" = 0x2C }
foreach ($r in $row.Keys) { for ($i = 0; $i -lt $r.Length; $i++) { $scan[[string]$r[$i]] = $row[$r] + $i } }
foreach ($k in ($Keys -split " " | Where-Object { $_ })) {
    $at, $key = $k -split ":", 2
    $key, $hold = $key -split "\+", 2
    if (-not $hold) { $hold = 120 }
    $left = [int]$at * 1000 - ((Get-Date) - $t0).TotalMilliseconds
    if ($left -gt 0 -and $p.WaitForExit([int]$left)) { break }
    if ($key -eq "CLOSE") { $p.Refresh(); [ScanKeys]::Close($p.MainWindowHandle) }
    elseif ($key -match '^CLICK@' -and -not $Foreground) { Write-Output "$key skipped (background)"; continue }
    elseif ($key -match '^CLICK@(\d+),(\d+)$') {
        $p.Refresh(); [ScanKeys]::Focus($p.MainWindowHandle); Start-Sleep -Milliseconds 100
        [ScanKeys]::Click([int]$Matches[1], [int]$Matches[2])
    }
    elseif (-not $Foreground) { $p.Refresh(); [ScanKeys]::PostPress($p.MainWindowHandle, [int[]]@($key.ToUpper() -split "~" | ForEach-Object { $scan[$_] }), [int]$hold) }
    else { $p.Refresh(); [ScanKeys]::Focus($p.MainWindowHandle); Start-Sleep -Milliseconds 100; [ScanKeys]::Press([int[]]@($key.ToUpper() -split "~" | ForEach-Object { $scan[$_] }), [int]$hold) }
    Write-Output "sent $key at $at s"
}
while (-not $p.HasExited) {
    $left = $Seconds * 1000 - ((Get-Date) - $t0).TotalMilliseconds
    if ($left -le 0) { break }
    if ($Shots) {
        if ($p.WaitForExit([int][Math]::Min($left, $Shots * 1000))) { break }
        Save-Shot ("{0:000}.png" -f [int]((Get-Date) - $t0).TotalSeconds)
    } elseif ($p.WaitForExit([int]$left)) { break }
}
if (-not $p.HasExited) {   # the process's windows, for the log
    Add-Type -Namespace W -Name Win -MemberDefinition @'
public delegate bool EnumProc(IntPtr h, IntPtr l);
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern int GetWindowTextA(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern int GetClassNameA(IntPtr h, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern int GetWindowLongA(IntPtr h, int i);
public struct RECT { public int Left, Top, Right, Bottom; }
'@
    $cb = [W.Win+EnumProc]{ param($h, $l)
        $wpid = 0; [W.Win]::GetWindowThreadProcessId($h, [ref]$wpid) | Out-Null
        if ($wpid -eq $p.Id) {
            $t = New-Object System.Text.StringBuilder 256; $c = New-Object System.Text.StringBuilder 256
            [W.Win]::GetWindowTextA($h, $t, 256) | Out-Null; [W.Win]::GetClassNameA($h, $c, 256) | Out-Null
            $r = New-Object W.Win+RECT; [W.Win]::GetWindowRect($h, [ref]$r) | Out-Null
            $script:wins += ("window {0} '{1}' class {2} visible {3} style {4:x8} at {5},{6} {7}x{8}" -f $h, $t, $c,
                [W.Win]::IsWindowVisible($h), [W.Win]::GetWindowLongA($h, -16), $r.Left, $r.Top, ($r.Right - $r.Left), ($r.Bottom - $r.Top))
        }
        $true }
    $script:wins = @()
    [W.Win]::EnumWindows($cb, [IntPtr]::Zero) | Out-Null
    $script:wins
}
if ($p.HasExited) { Write-Output ("game exited after {0:n1}s with code 0x{1:X8}" -f ((Get-Date) - $t0).TotalSeconds, $p.ExitCode) }
else { Write-Output "game still running after $Seconds s: closing it"; Stop-Process -Id $p.Id -Force }
} finally {   # also when the script is stopped (Ctrl+C, a pipeline that stops early)
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}
Start-Sleep -Seconds 1
if ($Frames) {
    Get-ChildItem $frameDir -Filter *.bmp | ForEach-Object {
        $img = [System.Drawing.Image]::FromFile($_.FullName)
        $img.Save(($_.FullName -replace '\.bmp$', '.png'), [System.Drawing.Imaging.ImageFormat]::Png); $img.Dispose()
        Remove-Item $_.FullName
    }
}
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match 'runblack' } | ForEach-Object { "WER: " + (($_.Message -split "`n")[0..4] -join " | ") }

Get-Content $log -ErrorAction SilentlyContinue | Select-Object -Last 60
