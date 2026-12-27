# Run with test-ui.ps1 -DisplayOnly. Never change the system's scale or resolution.
Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Threading;
public static class TitleDrag {
 [StructLayout(LayoutKind.Sequential)] struct Point {public int x,y;}
 [DllImport("user32")] static extern IntPtr WindowFromPhysicalPoint(Point p);
 [DllImport("user32")] static extern IntPtr GetAncestor(IntPtr h,uint flags);
 [DllImport("user32")] static extern IntPtr GetForegroundWindow();
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32")] static extern bool GetPhysicalCursorPos(out Point p);
 [DllImport("user32")] static extern bool SetPhysicalCursorPos(int x,int y);
 [DllImport("user32")] static extern short GetAsyncKeyState(int key);
 [DllImport("user32")] static extern void mouse_event(uint flags,uint x,uint y,uint data,UIntPtr extra);
 public static void Move(IntPtr h,uint pid,int x,int y){
  Point saved,p;
  uint owner;
  if(GetWindowThreadProcessId(h,out owner)==0 || owner!=pid || !GetPhysicalCursorPos(out saved)
     || GetAsyncKeyState(1)<0 || GetAsyncKeyState(2)<0)throw new Exception("No idle test window");
  try {
   if(!SetPhysicalCursorPos(x,y))throw new Exception("Cursor positioning failed");
   Thread.Sleep(120);
   if(!GetPhysicalCursorPos(out p)||p.x!=x||p.y!=y||GetForegroundWindow()!=h||
      GetAncestor(WindowFromPhysicalPoint(p),2)!=h)throw new Exception("Demo title bar not in foreground");
   mouse_event(2,0,0,0,UIntPtr.Zero);
   try {
    Thread.Sleep(120);
    for(int i=1;i<=8;i++){
     if(GetForegroundWindow()!=h || !SetPhysicalCursorPos(x+8*i,y+4*i))throw new Exception("Focus lost");
     Thread.Sleep(50);
    }
   } finally { mouse_event(4,0,0,0,UIntPtr.Zero); }
  } finally { SetPhysicalCursorPos(saved.x,saved.y); }
 }
}
'@
function Assert-DisplayControls([string[]]$ids){
 $rects=@()
 foreach($id in $ids){
  Assert-WithinWindow $id
  $control=(Wait-Control $id).Current
  if($control.IsOffscreen -or !$control.Name){throw "Missing visible accessible control $id"}
  foreach($rect in $rects){
   if($rect.IntersectsWith($control.BoundingRectangle)){throw "$id overlaps another control"}
  }
  $rects+=$control.BoundingRectangle
 }
}
function Test-IdleWindow([string]$draft){
 $servicePath=Join-Path (Split-Path $Executable) 'service/node.exe'
 $nodes=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'" |
  Where-Object ExecutablePath -eq $servicePath)
 if($nodes.Count -ne 1){throw 'Expected one private Node process'}
 $service=Get-Process -Id $nodes[0].ProcessId
 $clock=[Diagnostics.Stopwatch]::StartNew()
 $samples=0
 do{
  $proc.Refresh()
  $service.Refresh()
  if($proc.HasExited -or $service.HasExited -or !$proc.Responding){throw 'Desktop or service unavailable'}
  Assert-Goal "^$draft$"
  $null=Wait-Control '就绪' -ByName
  $samples++
  Write-Output ("T17 {0:N0}s private MiB desktop={1:N1} service={2:N1} handles={3}/{4}" -f
   $clock.Elapsed.TotalSeconds,($proc.PrivateMemorySize64/1MB),($service.PrivateMemorySize64/1MB),$proc.HandleCount,$service.HandleCount)
  if($clock.Elapsed.TotalMinutes -ge $SoakMinutes){break}
  Start-Sleep -Seconds 30
 }while($true)
 Write-Output "T17 idle samples=$samples, same processes and draft"
}
function Test-CrossDisplay([string]$draft,[uint32]$initialDpi){
 $handle=$proc.MainWindowHandle
 $changedDpi=$false
 $origin=[Windows.Forms.Screen]::FromHandle($handle)
 $peers=@([Windows.Forms.Screen]::AllScreens | Where-Object DeviceName -ne $origin.DeviceName)
 if(!$peers.Count){throw 'Cross-display test requires two active displays'}
 foreach($target in ($peers+@($origin))){
  $area=$target.WorkingArea
  # Center a small physical rectangle first, then resize in the target DPI.
  $x=[int]($area.Left+($area.Width-480)/2)
  $y=[int]($area.Top+($area.Height-420)/2)
  if(![DemoLayout]::SetWindowPos($handle,0,$x,$y,480,420,20)){throw "Cannot move to $($target.DeviceName)"}
  Start-Sleep -Milliseconds 500
  if([Windows.Forms.Screen]::FromHandle($handle).DeviceName -ne $target.DeviceName){throw "Window did not move to $($target.DeviceName)"}
  $dpi=[DemoLayout]::GetDpiForWindow($handle)
  if(!$dpi){throw 'DPI unavailable after moving the window'}
  $scale=$dpi/96.0
  $height=[Math]::Min(700,[int][Math]::Floor($area.Height/$scale)-12)
  $width=[Math]::Min(1100,[int][Math]::Floor($area.Width/$scale)-12)
  if($width -lt 800 -or $height -lt 450){throw "Not enough space on $($target.DeviceName) at DPI $dpi"}
  if(![DemoLayout]::SetWindowPos($handle,0,($area.Left+4),($area.Top+4),0,0,21)){throw 'Cannot position within target display'}
  Set-DemoSize $width $height
  Assert-DisplayControls @('Goal','Start','Sidebar','Theme','New','Search')
  Set-DemoSize 480 $height
  Assert-DisplayControls @('Goal','Start','Sidebar','Theme')
  (Wait-Control Goal).SetFocus()
  Assert-DemoFocus Goal
  Assert-Goal ('^'+[regex]::Escape($draft)+'$')
  if($target.DeviceName -eq $origin.DeviceName){
   if($dpi -ne $initialDpi){throw "Original DPI was $initialDpi, now $dpi"}
  }elseif($dpi -ne $initialDpi){$changedDpi=$true}
  Write-Output "T17 $($target.DeviceName) DPI=$dpi wide/narrow controls, focus and draft OK"
 }
 if(!$changedDpi){throw "Displays share the initial DPI $initialDpi. A mixed-DPI transition still needs verification"}
 Write-Output 'T17 mixed-DPI move and return passed'
}
function Test-DemoDisplay {
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  if($CrossDisplay -and [Windows.Forms.Screen]::AllScreens.Count -lt 2){
   throw 'Cross-display test requires two active displays'
  }
  Open-TestWindow
  $handle=$proc.MainWindowHandle
  $dpi=[DemoLayout]::GetDpiForWindow($handle)
  if(!$dpi -or ($ExpectedDpi -and $ExpectedDpi -ne $dpi)){throw "Expected DPI $ExpectedDpi, measured $dpi"}
  $area=[Windows.Forms.Screen]::FromHandle($handle).WorkingArea
  $scale=$dpi/96.0
  Write-Output "T17 DPI=$dpi scale=$($scale*100)% area=$area"
  $wide=[Math]::Min(1100,[int][Math]::Floor($area.Width/$scale)-12)
  $height=[Math]::Min(700,[int][Math]::Floor($area.Height/$scale)-12)
  if($wide -lt 800 -or $height -lt 450){throw 'Not enough desktop space for both layouts'}
  $pattern=$window.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern)
  if(!$pattern.Current.CanMaximize -or !$pattern.Current.CanMinimize){throw 'Missing window controls'}
  $pattern.SetWindowVisualState([Windows.Automation.WindowVisualState]::Normal)
  if(![DemoLayout]::SetWindowPos($handle,0,($area.Left+4),($area.Top+4),0,0,5)){throw 'Cannot position demo'}
  Set-DemoSize $wide $height
  $draft="Outman DPI $dpi"
  (Get-Field Goal).SetValue($draft)
  Assert-ReaderLabel Goal '任务目标'
  Assert-ReaderLabel Start '开始' 'Shift+Enter'
  Assert-DisplayControls @('Goal','Start','Sidebar','Theme','New','Search')
  Write-Output "T17 wide $wide x $height OK"
  if($DisplayPause){Start-Sleep -Seconds $DisplayPause}
  $pattern.SetWindowVisualState([Windows.Automation.WindowVisualState]::Maximized)
  Start-Sleep -Milliseconds 900
  if($pattern.Current.WindowVisualState -ne 'Maximized'){throw 'Maximize failed'}
  Assert-DisplayControls @('Goal','Start','New','Search')
  $pattern.SetWindowVisualState([Windows.Automation.WindowVisualState]::Normal)
  Start-Sleep -Milliseconds 900
  if($pattern.Current.WindowVisualState -ne 'Normal'){throw 'Restore failed'}
  Set-DemoSize 480 $height
  Assert-DisplayControls @('Goal','Start','Sidebar','Theme')
  if(Find-Control New){throw 'Sidebar did not collapse'}
  if($DragTitle){
   $before=$window.Current.BoundingRectangle
   if($before.Bottom+32 -gt $area.Bottom){throw 'Not enough space to drag'}
   [TitleDrag]::Move($handle,$proc.Id,[int]($before.Left+205*$scale),[int]($before.Top+22*$scale))
   Start-Sleep -Milliseconds 500
   $after=$window.Current.BoundingRectangle
   if([Math]::Abs($after.Left-$before.Left-64) -gt 2 -or [Math]::Abs($after.Top-$before.Top-32) -gt 2 -or
      $before.Width -ne $after.Width -or $before.Height -ne $after.Height){throw "Unexpected drag $before -> $after"}
   Write-Output "T17 title drag $before -> $after"
  }
  Assert-Goal "^$draft$"
  Write-Output "T17 narrow 480 x $height OK"
  if($DisplayPause){Start-Sleep -Seconds $DisplayPause}
  Press-Control Sidebar
  Assert-DemoFocus New
  Press-Key 27
  Assert-DemoFocus Sidebar
  (Wait-Control Goal).SetFocus()
  Assert-DemoFocus Goal
  Assert-Goal "^$draft$"
  if([DemoLayout]::GetDpiForWindow($handle) -ne $dpi){throw 'DPI changed during test'}
  Write-Output "T17 DPI $dpi maximize, restore, keyboard, draft OK"
  if($CrossDisplay){Test-CrossDisplay $draft $dpi}
  if($SoakMinutes){
   Set-DemoSize $wide $height
   Test-IdleWindow $draft
  }
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}
