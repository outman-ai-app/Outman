# Test only the isolated demo window, without sending global desktop input.
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DemoLayout {
 [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
 [DllImport("user32")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32")] public static extern uint GetDpiForWindow(IntPtr h);
 [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int height,uint flags);
 delegate bool WindowProc(IntPtr h, IntPtr arg);
 [DllImport("user32")] static extern bool EnumThreadWindows(uint thread,WindowProc callback,IntPtr arg);
 [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32")] static extern bool GetWindowRect(IntPtr hwnd,out Rect rect);
 public struct Rect {public int Left,Top,Right,Bottom;}
 public static IntPtr Popup(IntPtr main,uint process,int x,int y,out Rect rect){
  uint pid;
  uint thread=GetWindowThreadProcessId(main,out pid);
  if(thread==0 || pid!=process)throw new InvalidOperationException("Missing test window");
  IntPtr found=IntPtr.Zero;
  // Looking up a screen point alone can return an unrelated foreground window.
  EnumThreadWindows(thread,(h,arg)=>{
   Rect r;
   if(h==main || !IsWindowVisible(h) || !GetWindowRect(h,out r) ||
      x<r.Left || x>=r.Right || y<r.Top || y>=r.Bottom)return true;
   found=h;
   return false;
  },IntPtr.Zero);
  if(found==IntPtr.Zero || !GetWindowRect(found,out rect))
   throw new InvalidOperationException("Expected an isolated test popup");
  return found;
 }
 [DllImport("kernel32")] static extern uint GetCurrentThreadId();
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32")] static extern IntPtr GetForegroundWindow();
 public static bool ForegroundThread(IntPtr h) {
  uint pid;
  uint thread=GetWindowThreadProcessId(h,out pid);
  return thread!=0 && thread==GetWindowThreadProcessId(GetForegroundWindow(),out pid);
 }
 [DllImport("user32")] static extern bool AttachThreadInput(uint caller,uint target,bool attach);
 [DllImport("user32")] static extern bool GetKeyboardState([Out] byte[] keys);
 [DllImport("user32")] static extern bool SetKeyboardState(byte[] keys);
 [DllImport("user32")] static extern IntPtr GetFocus();
 [DllImport("user32")] static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr key,IntPtr data);
 [DllImport("user32")] static extern uint MapVirtualKey(uint key,uint mode);
 public static bool Ctrl(IntPtr h,uint process,uint vk) {return Chord(h,process,vk,false);}
 [DllImport("user32")] public static extern int GetWindowLong(IntPtr h,int index);
 public static bool ToggleTop(IntPtr h,uint process){return Chord(h,process,80,true,true);}
 public static bool ShiftEnter(IntPtr h,uint process) {return Chord(h,process,13,true);}
 public static bool ShiftTab(IntPtr h,uint process) {return Chord(h,process,9,true);}
 public static bool StopShortcut(IntPtr h,uint process) {return Chord(h,process,117,true,true);}
 static bool Chord(IntPtr h,uint process,uint vk,bool shift,bool ctrlShift=false) {
  uint pid;
  uint thread=GetWindowThreadProcessId(h,out pid), caller=GetCurrentThreadId();
  if(thread==0 || pid!=process || !AttachThreadInput(caller,thread,true))return false;
  try {
   IntPtr focus=GetFocus();
   if(focus==IntPtr.Zero || GetWindowThreadProcessId(focus,out pid)!=thread || pid!=process)return false;
   byte[] original=new byte[256];
   if(!GetKeyboardState(original))return false;
   byte[] keys=(byte[])original.Clone();
   if(shift)keys[16]=keys[160]=128;
   if(!shift||ctrlShift)keys[17]=keys[162]=128;
   if(!SetKeyboardState(keys))return false;
   try {
    int data=((int)MapVirtualKey(vk,0)<<16)|1;
    if(!PostMessage(focus,256,(IntPtr)vk,(IntPtr)data))return false;
    System.Threading.Thread.Sleep(120);
    if(!PostMessage(focus,257,(IntPtr)vk,(IntPtr)(data|unchecked((int)0xc0000000))))
     throw new InvalidOperationException("Failed to release demo key");
    return true;
   } finally { SetKeyboardState(original); }
  } finally { AttachThreadInput(caller,thread,false); }
 }
}
'@
function Set-DemoSize([int]$width,[int]$height){
 $h=$proc.MainWindowHandle
 $scale=[DemoLayout]::GetDpiForWindow($h)/96.0
 if(![DemoLayout]::SetWindowPos($h,0,0,0,[int]($width*$scale),[int]($height*$scale),22)){throw 'Demo resize failed'}
 Start-Sleep -Milliseconds 420
 for($i=0;$i -lt 20;$i++){
  if($proc.HasExited){throw "Window exited during resize: $($proc.ExitCode)"}
  $rect=$window.Current.BoundingRectangle
  if(!$rect.IsEmpty -and [Math]::Abs($rect.Width/$scale-$width) -le 2 -and [Math]::Abs($rect.Height/$scale-$height) -le 2){return}
  Start-Sleep -Milliseconds 100
 }
 throw "Wrong bounds $rect at scale $scale"
}
function Save-LayoutShot([string]$name,$popupItem=$null){
 if(!$Screenshots){return}
 Start-Sleep -Milliseconds 320
 $h=$proc.MainWindowHandle
 $scale=[DemoLayout]::GetDpiForWindow($h)/96.0
 $r=$window.Current.BoundingRectangle
 $bmp=[Drawing.Bitmap]::new([int]$r.Width,[int]$r.Height)
 try{
  $g=[Drawing.Graphics]::FromImage($bmp)
  $dc=$g.GetHdc()
  try{if(![DemoLayout]::PrintWindow($h,$dc,2)){throw 'Capture failed'}}finally{$g.ReleaseHdc($dc);$g.Dispose()}
  # WinUI paints ComboBox menus in separate windows. Capture only the test process.
  if($popupItem){
   $item=$popupItem.Current.BoundingRectangle
   $rect=[DemoLayout+Rect]::new()
   $popup=[DemoLayout]::Popup($h,$proc.Id,[int]($item.Left+$item.Width/2),[int]($item.Top+$item.Height/2),[ref]$rect)
   $layer=[Drawing.Bitmap]::new(($rect.Right-$rect.Left),($rect.Bottom-$rect.Top))
   try{
    $g=[Drawing.Graphics]::FromImage($layer)
    $dc=$g.GetHdc()
    try{if(![DemoLayout]::PrintWindow($popup,$dc,2)){throw 'Popup capture failed'}}finally{$g.ReleaseHdc($dc);$g.Dispose()}
    # PrintWindow fills the transparent outer area of the popup with black.
    $layer.MakeTransparent([Drawing.Color]::Black)
    $g=[Drawing.Graphics]::FromImage($bmp)
    try{$g.DrawImageUnscaled($layer,[int]($rect.Left-$r.Left),[int]($rect.Top-$r.Top))}finally{$g.Dispose()}
   }finally{$layer.Dispose()}
  }
  $small=[Drawing.Bitmap]::new($bmp,[int]($r.Width/$scale),[int]($r.Height/$scale))
  try{$small.Save("$root/docs/screenshots/layout-$name.png")}finally{$small.Dispose()}
 }finally{$bmp.Dispose()}
}
function Assert-DemoFocus([string]$id){
 for($i=0;$i -lt 25;$i++){
  $item=Find-Control $id
  if($item -and $item.Current.HasKeyboardFocus){Write-Verbose "Focus $id";return}
  Start-Sleep -Milliseconds 80
 }
 $focus=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::HasKeyboardFocusProperty,$true))
 Save-LayoutShot focus-error
 throw "Expected focus $id, actual $($focus.Current.AutomationId) $($focus.Current.Name) enabled $($item.Current.IsEnabled) at $($MyInvocation.ScriptLineNumber)"
}
function Press-DemoCtrl([int]$vk){
 if($vk -notin 13,66,67,70,75,78,83,188){throw 'Unexpected shortcut'}
 for($i=0;$i -lt 20;$i++){
  if($proc.HasExited){throw "Window exited before Ctrl+$vk"}
  if([DemoLayout]::Ctrl($proc.MainWindowHandle,$proc.Id,$vk)){break}
  Start-Sleep -Milliseconds 100
 }
 if($i -eq 20){throw "No focused demo control for Ctrl+$vk"}
 Start-Sleep -Milliseconds 340
}
function Assert-ReaderLabel([string]$id,[string]$label,[string]$key=''){
 $item=(Wait-Control $id).Current
 if($item.Name -ne $label -or ($key -and $item.AcceleratorKey -ne $key)){throw "Wrong accessible name or key for $id ($($item.Name), $($item.AcceleratorKey))"}
}
function Test-WorkspaceLayout {
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  Open-TestWindow
  Write-Output "T17 window DPI $([DemoLayout]::GetDpiForWindow($proc.MainWindowHandle))"
  # The 175% test desktop has a vertical track limit below 900 effective pixels.
  Set-DemoSize 1440 810
  Assert-ReaderLabel Goal '任务目标'
  Assert-ReaderLabel New '新建会话' 'Ctrl+N'
  Assert-ReaderLabel Search '搜索任务' 'Ctrl+K'
  Assert-ReaderLabel Agent '选择 Agent'
  Assert-ReaderLabel Start '开始' 'Shift+Enter'
  Assert-WithinWindow IdeaDoc
  Save-LayoutShot home
  (Wait-Control Goal).SetFocus()
  (Get-Field Goal).SetValue('第一行')
  Press-Key 13
  Assert-Goal '[\r\n]'
  if(!(Find-Control Start)){throw 'Enter submitted draft'}
  Write-Output 'T17 accessible names, accelerators and plain Enter'
  if($Chords){
   Assert-DemoFocus Goal
   Press-DemoCtrl 75; Assert-DemoFocus Search
   Press-Key 27; Assert-DemoFocus Goal
   Press-DemoCtrl 188; $null=Wait-Control KeyLabel0; Assert-DemoFocus Pref0
   Press-Key 27; Assert-DemoFocus Goal
   if(Find-Control Settings){throw 'Esc did not leave settings'}
   Press-DemoCtrl 188; Assert-DemoFocus Pref0
   foreach($next in 'Pref1','Pref2','Pref4','Pref3','UiLanguage','RestoreSessions','ContinueUpdate','StayOnTop','CloseAction','ConfirmExit','SetLight'){Press-Key 9; Assert-DemoFocus $next}
   Press-Control Done; Assert-DemoFocus Goal
   Press-DemoCtrl 66
   if(Find-Control New){throw 'Sidebar stayed open'}
   Press-DemoCtrl 75; Assert-DemoFocus Search
   Press-DemoCtrl 78; Assert-DemoFocus Goal
   Press-Control Schedule; Press-Control Preset0
   (Wait-Control PlanName).SetFocus()
   Press-DemoCtrl 83; $null=Wait-Control EditPlan0
   Press-DemoCtrl 78; Assert-DemoFocus Goal
   Write-Output 'T17 Ctrl+K Ctrl+, Ctrl+B Ctrl+N Ctrl+S'
  }
  Set-DemoSize 1100 720
  (Get-Field Goal).SetValue("中文输入测试`r第二行")
  (Wait-Control Goal).SetFocus()
  if($Chords){
   Assert-DemoFocus Goal
   Press-DemoCtrl 13
   if(!(Find-Control Start)){throw 'Old Ctrl+Enter shortcut submitted draft'}
   if(![DemoLayout]::ShiftEnter($proc.MainWindowHandle,$proc.Id)){throw 'No focus for Shift+Enter'}
  }else{Press-Control Start}
  Wait-Evidence 'exit 1'
  $null=Wait-Control Repair
  if($Chords){Write-Output 'T17 Shift+Enter submitted a two-line demo task and reached the expected first check failure'}
  Assert-ReaderLabel Goal '续聊消息'
  Assert-ReaderLabel ResizePane '详情栏宽度'
  Assert-WithinWindow Repair
  Save-LayoutShot review
  $grip=Wait-Control ResizePane
  $grip.SetFocus()
  $before=$grip.Current.BoundingRectangle.Left
  Press-Key 37
  if($grip.Current.BoundingRectangle.Left -ge $before){throw 'Left did not widen the pane'}
  Press-Key 39
  if([Math]::Abs($grip.Current.BoundingRectangle.Left-$before) -gt 1){throw 'Right did not restore the width'}
  Press-Key 37
  $saved=$grip.Current.ItemStatus
  Close-TestWindow; Open-TestWindow
  $grip=Wait-Control ResizePane
  if($grip.Current.ItemStatus -ne $saved){throw 'Pane width was lost on reopen'}
  $grip.SetFocus(); Press-Key 36
  if($grip.Current.ItemStatus -ne '310 px'){throw 'Home did not reset details'}
  Write-Output 'T17 two-line draft, resized and reopened review pane, Home reset'
  Set-DemoSize 510 740
  if(Find-Control ResizePane){throw 'Splitter visible in single-column mode'}
  Press-Control Inspector; Assert-DemoFocus HidePane
  Press-Key 27; Assert-DemoFocus Inspector
  Press-Control Sidebar; Assert-DemoFocus New
  Save-LayoutShot drawer
  Press-Key 27; Assert-DemoFocus Sidebar
  Press-Control Sidebar; Press-Control Options
  (Get-ScrollView Settings).SetScrollPercent(-1,100)
  Assert-WithinWindow KeyLabel11
  function Show-SubmitShortcut {
   $view=Get-ScrollView Settings
   $label=Wait-Control KeyLabel2
   $top=(Wait-Control Settings).Current.BoundingRectangle.Top
   for($i=0;$i -lt 14 -and ($label.Current.IsOffscreen -or $label.Current.BoundingRectangle.Top -lt ($top+30));$i++){
    $view.Scroll([Windows.Automation.ScrollAmount]::NoAmount,[Windows.Automation.ScrollAmount]::SmallDecrement)
    Start-Sleep -Milliseconds 120
   }
   Assert-WithinWindow KeyLabel2
   $null=Wait-Control 'Shift + Enter' -ByName
  }
  Show-SubmitShortcut
  Save-LayoutShot shortcuts
  Press-Control Language; Press-Control Theme
  Wait-Evidence 'Reset width'
  Set-DemoSize 1100 720
  (Get-ScrollView Settings).SetScrollPercent(-1,100)
  Show-SubmitShortcut
  Save-LayoutShot shortcuts-en
  Assert-ReaderLabel New 'New session' 'Ctrl+N'
  Assert-ReaderLabel Search 'Search tasks' 'Ctrl+K'
  Press-Control New
  Assert-ReaderLabel Goal 'Task goal'
  Assert-ReaderLabel Agent 'Choose agent'
  foreach($view in 'Overview','Inbox','Artifacts','Schedule','Market','Usage','Options'){
   Press-Control $view
   Set-DemoSize 480 660
   Assert-WithinWindow Sidebar
   Assert-WithinWindow Theme
   Save-LayoutShot "narrow-$view"
   Set-DemoSize 1100 720
  }
  Write-Output 'T17 drawer and inspector focus, bilingual labels, 1440/1100/510/480 layouts'
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}
