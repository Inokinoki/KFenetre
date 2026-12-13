Add-Type @"
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public class W { public delegate bool CB(IntPtr h, IntPtr l);
[DllImport("user32.dll")] static extern bool EnumWindows(CB cb, IntPtr l);
[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
[DllImport("user32.dll")] static extern long GetWindowLongPtr(IntPtr h,int i);
[DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f);
public static List<IntPtr> Handles(uint[] ids){var o=new List<IntPtr>(); EnumWindows((h,l)=>{uint p; GetWindowThreadProcessId(h,out p); if(Array.IndexOf(ids,p)>=0 && IsWindowVisible(h)) o.Add(h); return true;},IntPtr.Zero); return o;}
public static bool Rect(IntPtr h,out RECT r){return GetWindowRect(h,out r);}
public struct RECT { public int L,T,R,B; }
public static List<string> Dump(uint[] ids) { var o=new List<string>();
 EnumWindows((h,l)=>{ uint p; GetWindowThreadProcessId(h,out p);
  if (Array.IndexOf(ids,p)>=0){ RECT r; GetWindowRect(h,out r); var c=new StringBuilder(100); GetClassName(h,c,100);
   o.Add(string.Format("pid={0} vis={1} {2} [{3},{4},{5},{6}] ex=0x{7:x}",p,IsWindowVisible(h),c,r.L,r.T,r.R,r.B,GetWindowLongPtr(h,-20))); }
  return true; }, IntPtr.Zero); return o; } }
"@
$ids=[uint32[]]((Get-Process plasmashell -EA SilentlyContinue).Id)
[W]::Dump($ids) | Out-File C:\Users\Inoki\craft-bootstrap\wins.txt
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
$b=[Windows.Forms.SystemInformation]::VirtualScreen
$bmp=New-Object Drawing.Bitmap $b.Width,$b.Height
[Drawing.Graphics]::FromImage($bmp).CopyFromScreen($b.Left,$b.Top,0,0,$bmp.Size)
$bmp.Save("C:\Users\Inoki\craft-bootstrap\screen1.png")

$i=0
foreach($h in [W]::Handles($ids)){ $r=New-Object W+RECT; [W]::Rect($h,[ref]$r)|Out-Null
 $w=$r.R-$r.L; $hh=$r.B-$r.T; if($w -le 0 -or $hh -le 0){continue}
 $bm=New-Object Drawing.Bitmap $w,$hh; $g=[Drawing.Graphics]::FromImage($bm); $dc=$g.GetHdc()
 [W]::PrintWindow($h,$dc,2)|Out-Null; $g.ReleaseHdc($dc); $bm.Save("C:\Users\Inoki\craft-bootstrap\win$i.png"); $i++ }
Add-Type -AssemblyName System.Windows.Forms
$s=[Windows.Forms.Screen]::PrimaryScreen
("WORKAREA " + $s.WorkingArea.ToString() + " BOUNDS " + $s.Bounds.ToString()) | Out-File -Append C:\Users\Inoki\craft-bootstrap\wins.txt
