# KFenetre "Explorer hidden" mode (non-persistent, no Winlogon change, no process killing).
# Explorer keeps running (Windows would respawn it anyway) but its taskbar windows are hidden and its
# taskbar is set to auto-hide so it releases the work area; Plasma runs with KFENETRE_MODE=replace.
# Everything is undone when plasmashell exits, never starts within 60 s, or when the flag file
# %LOCALAPPDATA%\kfenetre\restore-explorer.flag is created. Run in the interactive session.
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$flagDir = Join-Path $env:LOCALAPPDATA 'kfenetre'; New-Item -ItemType Directory -Force $flagDir | Out-Null
$flag = Join-Path $flagDir 'restore-explorer.flag'; Remove-Item $flag -EA SilentlyContinue
$log = Join-Path $flagDir 'replace-trial.log'
function Log($m) { "$(Get-Date -Format s) $m" | Out-File -Append $log }
Add-Type @"
using System; using System.Runtime.InteropServices;
public class TB {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t);
  [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("shell32.dll")] static extern UIntPtr SHAppBarMessage(uint msg, ref APPBARDATA d);
  [StructLayout(LayoutKind.Sequential)] struct APPBARDATA { public uint cbSize; public IntPtr hWnd; public uint uCallbackMessage; public uint uEdge; public int l,t,r,b; public IntPtr lParam; }
  public static int GetState(){ var d=new APPBARDATA(); d.cbSize=(uint)Marshal.SizeOf(d); return (int)SHAppBarMessage(4,ref d); }
  public static void SetState(int s){ var d=new APPBARDATA(); d.cbSize=(uint)Marshal.SizeOf(d); d.hWnd=FindWindow("Shell_TrayWnd",null); d.lParam=(IntPtr)s; SHAppBarMessage(10,ref d); }
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);
  // Explorer's own taskbar windows only: kfenetre-tray also creates a Shell_TrayWnd (titled "KFenetreTray").
  static void Each(Action<IntPtr> f){
    foreach(var cls in new[]{"Shell_TrayWnd","Shell_SecondaryTrayWnd"}){
      IntPtr h=IntPtr.Zero;
      while((h=FindWindowEx(IntPtr.Zero,h,cls,null))!=IntPtr.Zero){
        var sb=new System.Text.StringBuilder(64); GetWindowText(h,sb,64);
        if(sb.ToString()!="KFenetreTray") f(h);
      }
    }
  }
  public static void Hide(){ Each(h=>{ if(IsWindowVisible(h)) ShowWindow(h,0); }); }
  public static void Show(){ Each(h=>ShowWindow(h,5)); }
}
"@
function Restore {
    Log 'restoring Explorer taskbar'
    Get-Process plasmashell, kfenetre-globalaccel -EA SilentlyContinue | Stop-Process -Force
    [TB]::SetState($script:origState)
    [TB]::Show()
}
Log 'start (hide mode)'
$script:origState = [TB]::GetState()      # bit0 = autohide, bit1 = always-on-top
Log "original taskbar state $script:origState"
[TB]::SetState($script:origState -bor 1)  # auto-hide: releases the work area
$env:KFENETRE_MODE = 'replace'
$p = Start-Process cmd.exe -ArgumentList '/c', "`"$root\launch-plasmashell.cmd`"" -WindowStyle Hidden -PassThru
$t0 = Get-Date; $seen = $false
while ($true) {
    Start-Sleep -Milliseconds 500
    [TB]::Hide()
    $ps = Get-Process plasmashell -EA SilentlyContinue
    if ($ps) { $seen = $true } elseif ($seen) { Log 'plasmashell exited'; break }
    if (-not $seen -and ((Get-Date) - $t0).TotalSeconds -gt 60) { Log 'plasmashell never started'; break }
    if (Test-Path $flag) { Log 'restore flag'; break }
}
Restore
Remove-Item $flag -EA SilentlyContinue
