# Hover without clicking. Send the stop shortcut to the isolated demo window only.
function Test-WindowTooltip {
 Add-Type -AssemblyName System.Windows.Forms
 Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Collections.Generic;
public static class TooltipWindows {
 delegate bool Callback(IntPtr hwnd,IntPtr arg);
 [DllImport("user32")] static extern bool EnumThreadWindows(uint thread,Callback cb,IntPtr arg);
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32")] public static extern bool SetPhysicalCursorPos(int x,int y);
 [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32")] static extern void mouse_event(uint flags,uint dx,uint dy,uint data,UIntPtr extra);
 [DllImport("user32")] static extern int GetSystemMetrics(int metric);
 public static void Hover(int x, int y) {
  int w=GetSystemMetrics(0);
  int h=GetSystemMetrics(1);
  mouse_event(32769,(uint)((x+0.5)*65536/w),(uint)((y+0.5)*65536/h),0,UIntPtr.Zero);
 }
 public static IntPtr[] Popups(IntPtr main, uint owner) {
  uint pid;
  var thread=GetWindowThreadProcessId(main,out pid);
  if(pid!=owner)throw new Exception("Wrong window owner");
  var handles=new List<IntPtr>();
  EnumThreadWindows(thread,(h,p)=>{if(main!=h&&IsWindowVisible(h))handles.Add(h);return true;},IntPtr.Zero);
  return handles.ToArray();
 }
}
"@
 Open-TestWindow
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 $initial=[Windows.Forms.Cursor]::Position
 $target=$initial
 try{
  Set-DemoSize 1150 690
  (Wait-Control Goal).SetFocus()
  Start-Sleep -Milliseconds 300
  $tooltipFilter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ToolTip)
  foreach($id in 'Schedule','Market','Usage','Theme','Start'){
   $bounds=(Wait-Control $id).Current.BoundingRectangle
   $point=[Windows.Point]::new([int]($bounds.Left+$bounds.Width/2),[int]($bounds.Top+$bounds.Height/2))
   $hit=[Windows.Automation.AutomationElement]::FromPoint($point)
   if($hit.Current.ProcessId -ne $proc.Id -or [Windows.Forms.Cursor]::Position -ne $target -or [Windows.Forms.Control]::MouseButtons -ne 'None'){throw 'Test window covered or mouse in use'}
   $target=[Drawing.Point]::new($point.X,$point.Y)
   if([TooltipWindows]::GetForegroundWindow() -ne $proc.MainWindowHandle){throw 'Test window lost focus'}
   $null=[TooltipWindows]::SetPhysicalCursorPos($target.X-10,$target.Y)
   Start-Sleep -Milliseconds 120
   [TooltipWindows]::Hover($target.X,$target.Y)
   $seen=@()
   for($i=0;$i -lt 12;$i++){
    Start-Sleep -Milliseconds 120
    if([Windows.Forms.Cursor]::Position -ne $target){throw 'Mouse moved during tooltip test'}
    foreach($h in [TooltipWindows]::Popups($proc.MainWindowHandle,$proc.Id)){
     try{
      $popup=[Windows.Automation.AutomationElement]::FromHandle($h)
      foreach($part in $popup.FindAll([Windows.Automation.TreeScope]::Subtree,[Windows.Automation.Condition]::TrueCondition)){
       if(!$part.Current.IsOffscreen -and $part.Current.Name){$seen+=$part.Current.Name}
      }
     }catch [Windows.Automation.ElementNotAvailableException]{continue}
    }
    foreach($tip in $window.FindAll([Windows.Automation.TreeScope]::Descendants,$tooltipFilter)){
     if(!$tip.Current.IsOffscreen -and $tip.Current.Name){$seen+=$tip.Current.Name}
    }
   }
   Write-Output "$id hover [$((@($seen|Select-Object -Unique)) -join ', ')]"
   if($id -eq 'Start' -and !($seen -match 'Shift\+Enter')){throw 'Explicit tooltip not observed'}
   if($seen -match 'Ctrl\+Shift\+F6'){throw "Unrelated Stop shortcut at $id"}
  }
 }finally{
  if([Windows.Forms.Cursor]::Position -eq $target){[Windows.Forms.Cursor]::Position=$initial}
  $null=[DemoLayout]::SetThreadDpiAwarenessContext($old)
 }
 $picker=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 (Get-Field Goal).SetValue('测试停止快捷键')
 Press-Control Start
 $null=Wait-Control Allow
 Assert-ReaderLabel Stop '停止' 'Ctrl+Shift+F6'
 (Wait-Control Goal).SetFocus()
 if(![DemoLayout]::StopShortcut($proc.MainWindowHandle,$proc.Id)){throw 'No isolated shortcut target'}
 Wait-Evidence '已取消'
 if(Find-Control Allow){throw 'Approval remained active after cancellation'}
 Write-Output 'Ctrl+Shift+F6 cancelled the isolated task and dismissed approval'
}
