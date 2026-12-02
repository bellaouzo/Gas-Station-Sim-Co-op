# Win32 window helpers for the launch scripts. Dot-source it.
# Positions use the visible frame (DWM extended frame bounds): Windows 10/11 windows carry an
# invisible resize border, so plain GetWindowRect coordinates leave gaps between windows.

$source = @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class __NAME__ {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }

    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hgt, uint flags);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr h, int attr, out RECT r, int size);

    public static Dictionary<string, IntPtr> WindowsOf(uint pid) {
        var found = new Dictionary<string, IntPtr>();
        EnumWindows((h, l) => {
            uint owner;
            GetWindowThreadProcessId(h, out owner);
            if (owner == pid && IsWindowVisible(h)) {
                var c = new StringBuilder(256);
                GetClassName(h, c, 256);
                if (!found.ContainsKey(c.ToString())) found[c.ToString()] = h;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static RECT Visible(IntPtr h) {
        RECT r;
        if (DwmGetWindowAttribute(h, 9 /* DWMWA_EXTENDED_FRAME_BOUNDS */, out r, Marshal.SizeOf(typeof(RECT))) != 0)
            GetWindowRect(h, out r);
        return r;
    }
}
"@

# A PowerShell session can't replace a type it already compiled, so an older copy of these helpers from
# an earlier run in the same window would stay loaded. Naming the type after its source avoids that.
$sha = [System.Security.Cryptography.SHA256]::Create()
$hash = -join ($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($source))[0..5] | ForEach-Object { $_.ToString('x2') })
$typeName = "GssWin_$hash"
if (-not ($typeName -as [type])) {
    Add-Type ($source -replace '__NAME__', $typeName)
}
$script:GssWin = [type]$typeName
$script:GssRect = [type]"$typeName+RECT"

# Game window, UE4SS text console and UE4SS Debugging Tools window of one game process.
function Get-GameWindows([int] $ProcessId) {
    $w = $GssWin::WindowsOf([uint32]$ProcessId)
    [pscustomobject]@{
        Game    = $w['UnrealWindow']
        Console = $w['ConsoleWindowClass']
        Gui     = $w['GLFW30']
    }
}

function Get-VisibleRect([IntPtr] $Handle) {
    $r = $GssWin::Visible($Handle)
    [pscustomobject]@{ X = $r.L; Y = $r.T; Width = $r.R - $r.L; Height = $r.B - $r.T }
}

function Set-Minimized([IntPtr] $Handle) {
    if (-not $GssWin::IsIconic($Handle)) {
        [void]$GssWin::ShowWindow($Handle, 6)  # SW_MINIMIZE
    }
}

# Un-minimizes a window without taking focus from the game.
function Set-Restored([IntPtr] $Handle) {
    if ($GssWin::IsIconic($Handle)) {
        [void]$GssWin::ShowWindow($Handle, 4)  # SW_SHOWNOACTIVATE
    }
}

# Visible frame size minus client size: the title bar and borders this window has.
function Get-FrameExtra([IntPtr] $Handle) {
    $vis = Get-VisibleRect $Handle
    $client = [Activator]::CreateInstance($GssRect)
    [void]$GssWin::GetClientRect($Handle, [ref]$client)
    [pscustomobject]@{ Width = $vis.Width - ($client.R - $client.L); Height = $vis.Height - ($client.B - $client.T) }
}

function Test-VisibleRect([IntPtr] $Handle, [int] $X, [int] $Y, [int] $Width, [int] $Height) {
    $r = Get-VisibleRect $Handle
    ([math]::Abs($r.X - $X) -le 2) -and ([math]::Abs($r.Y - $Y) -le 2) -and
    ([math]::Abs($r.Width - $Width) -le 2) -and ([math]::Abs($r.Height - $Height) -le 2)
}

# Moves a window so its visible frame covers exactly (X, Y, Width, Height).
function Set-VisibleRect([IntPtr] $Handle, [int] $X, [int] $Y, [int] $Width, [int] $Height, [switch] $TopMost,
    [switch] $NoActivate) {
    $insertAfter = if ($TopMost) { [IntPtr](-1) } else { [IntPtr]::Zero }  # HWND_TOPMOST / HWND_TOP
    $flags = if ($TopMost) { 0x0040 } else { 0x0040 -bor 0x0004 }          # SWP_SHOWWINDOW, + SWP_NOZORDER
    if ($NoActivate) { $flags = $flags -bor 0x0010 }                        # SWP_NOACTIVATE
    [void]$GssWin::SetWindowPos($Handle, $insertAfter, $X, $Y, $Width, $Height, $flags)
    # Grow the outer rect by the invisible border the window turned out to have.
    $outer = [Activator]::CreateInstance($GssRect)
    [void]$GssWin::GetWindowRect($Handle, [ref]$outer)
    $vis = $GssWin::Visible($Handle)
    $left = $vis.L - $outer.L; $top = $vis.T - $outer.T
    $right = $outer.R - $vis.R; $bottom = $outer.B - $vis.B
    [void]$GssWin::SetWindowPos($Handle, $insertAfter, $X - $left, $Y - $top, $Width + $left + $right,
        $Height + $top + $bottom, $flags)
}
