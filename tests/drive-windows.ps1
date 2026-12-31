# Uses Venule like a person would, on Windows, beside tests\server.py, as
# tests/drive-linux.sh does on Linux. Run it as:
#   python tests\server.py
#   tests\drive-windows.ps1 build\venule.exe C:\pictures
# It moves the window to the top left of the screen at 1240 by 800, the size
# that the Linux pictures have, so the places it clicks are the same.
param(
    [Parameter(Mandatory = $true)][string]$App,
    [Parameter(Mandatory = $true)][string]$Out
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Win {
    [StructLayout(LayoutKind.Sequential)]
    public struct Point { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(
        IntPtr w);
    [DllImport("user32.dll")] public static extern bool MoveWindow(
        IntPtr w, int x, int y, int width, int height, bool repaint);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(
        IntPtr w, ref Point p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(
        int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(
        uint flags, uint x, uint y, uint data, UIntPtr extra);
}
'@

$App = (Resolve-Path $App).Path
New-Item -ItemType Directory -Force $Out | Out-Null
$env:VENULE_HOME = Join-Path $env:TEMP ("venule-" + [guid]::NewGuid())
$env:NO_PROXY = 'localhost,127.0.0.1'
$proc = $null
$win = [IntPtr]::Zero

# Starts Venule and waits for its window.
function Open-Window {
    $script:proc = Start-Process $App -PassThru
    $script:win = [IntPtr]::Zero
    for ($i = 0; $i -lt 60 -and $script:win -eq [IntPtr]::Zero; $i++) {
        Start-Sleep -Milliseconds 500
        $script:proc.Refresh()
        if ($script:proc.MainWindowTitle -eq 'Venule') {
            $script:win = $script:proc.MainWindowHandle
        }
    }
    if ($script:win -eq [IntPtr]::Zero) { Fail 'opening the window' }
    [Win]::MoveWindow($script:win, 0, 0, 1240, 800, $true) | Out-Null
    [Win]::SetForegroundWindow($script:win) | Out-Null
    Start-Sleep -Seconds 2
}
function Shot([string]$name) {
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bitmap = New-Object System.Drawing.Bitmap $screen.Width, $screen.Height
    $g = [System.Drawing.Graphics]::FromImage($bitmap)
    $g.CopyFromScreen($screen.Location, [System.Drawing.Point]::Empty,
        $screen.Size)
    $bitmap.Save((Join-Path $Out "$name.png"))
    $g.Dispose(); $bitmap.Dispose()
}
function Fail([string]$what) {
    Shot 'failed'
    if ($proc) { Stop-Process -Id $proc.Id -ErrorAction SilentlyContinue }
    throw "FAILED: $what"
}
# A click at a place in the window, as the Linux driver counts it.
function Click([int]$x, [int]$y) {
    $p = New-Object Win+Point
    $p.X = $x; $p.Y = $y
    [Win]::ClientToScreen($win, [ref]$p) | Out-Null
    [Win]::SetCursorPos($p.X, $p.Y) | Out-Null
    Start-Sleep -Milliseconds 200
    [Win]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero)
    [Win]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 600
}
function Keys([string]$keys) {
    [System.Windows.Forms.SendKeys]::SendWait($keys)
    Start-Sleep -Milliseconds 500
}
function Paste([string]$text) {
    [System.Windows.Forms.Clipboard]::SetText($text)
    Keys '^v'
}
# What the reply pane holds, by way of the clipboard.
function Reply {
    Click 800 600; Keys '^a'; Keys '^c'
    [System.Windows.Forms.Clipboard]::GetText()
}
function Has([string]$text, [string]$what) {
    if (-not (Reply).Contains($text)) { Fail $what }
}

Open-Window
Shot 'start'

# A pasted curl command, sent with Ctrl+Enter.
Keys '^n'; Click 700 152
Paste "curl -X PATCH 'localhost:8765/c?q=1' -d a=1"
Shot 'curl'
Keys '^{ENTER}'; Start-Sleep -Seconds 1
Has '"method": "PATCH"' 'a pasted curl command'
Shot 'sent'

# A redirect, and what was sent for each step of it.
Keys '^n'; Click 700 152
Paste 'localhost:8765/moved'
Keys '^{ENTER}'; Start-Sleep -Seconds 2
Click 507 468; Shot 'sent-tab'
Click 369 468

# A saved request is there after a restart.
Keys '^s'; Start-Sleep -Milliseconds 500
Stop-Process -Id $proc.Id
Start-Sleep -Seconds 1
Open-Window
Shot 'restart'
Stop-Process -Id $proc.Id
Write-Output 'All went as it should.'
