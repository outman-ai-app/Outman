# By default use callbacks on the demo HWND. -TrayMouse opts into Explorer mouse input.
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class DemoTray {
 [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32")] static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint owner);
 delegate bool Visitor(IntPtr window,IntPtr state);
 [DllImport("user32")] static extern bool EnumThreadWindows(uint thread,Visitor visit,IntPtr state);
 [DllImport("user32")] static extern IntPtr GetWindow(IntPtr h,uint flag);
 [DllImport("user32")] static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32")] static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [StructLayout(LayoutKind.Sequential)] struct IconId {
  public int size; public IntPtr window; public uint id; public Guid guid;
 }
 [StructLayout(LayoutKind.Sequential)] struct Rect { public int left,top,right,bottom; }
 [StructLayout(LayoutKind.Sequential)] public struct Point { public int x,y; }
 [StructLayout(LayoutKind.Sequential)] struct MouseInput {
  public int x,y; public uint data,flags,time; public IntPtr extra;
 }
 [StructLayout(LayoutKind.Sequential)] struct Input {
  public uint type; public MouseInput mouse;
 }
 [DllImport("shell32")] static extern int Shell_NotifyIconGetRect(ref IconId icon,out Rect rect);
 [DllImport("user32")] public static extern bool SetPhysicalCursorPos(int x,int y);
 [DllImport("user32")] public static extern bool GetPhysicalCursorPos(out Point p);
 [DllImport("user32")] static extern uint SendInput(uint count,Input[] input,int size);
 public static bool Hit(IntPtr window,int pid,int x,int y){
  uint owner;
  var icon=new IconId{size=Marshal.SizeOf(typeof(IconId)),window=window,id=1};
  Rect r;
  return GetWindowThreadProcessId(window,out owner)!=0 && owner==pid &&
   Shell_NotifyIconGetRect(ref icon,out r)>=0 && x>=r.left && x<r.right && y>=r.top && y<r.bottom;
 }
 public static void Click(IntPtr window,int pid,int x,int y,bool right){
  Point p;
  if(!GetPhysicalCursorPos(out p)||p.x!=x||p.y!=y||!Hit(window,pid,x,y))
   throw new InvalidOperationException("Cursor or demo icon moved");
  var pair=new Input[2];
  pair[0].mouse.flags=right?8u:2u;
  pair[1].mouse.flags=right?16u:4u;
  if(SendInput(2,pair,Marshal.SizeOf(typeof(Input)))!=2)
   throw new InvalidOperationException("Mouse input failed");
 }
 public static bool HasWindowIcons(IntPtr h){
  // WM_GETICON with ICON_SMALL and ICON_BIG
  return SendMessage(h,0x7f,IntPtr.Zero,IntPtr.Zero)!=IntPtr.Zero &&
         SendMessage(h,0x7f,(IntPtr)1,IntPtr.Zero)!=IntPtr.Zero;
 }
 public static void Post(IntPtr h,int pid,uint msg,int w,int l){
  uint owner;
  if(GetWindowThreadProcessId(h,out owner)==0||owner!=pid||!PostMessage(h,msg,(IntPtr)w,(IntPtr)l))
   throw new InvalidOperationException("Expected demo window");
 }
 [DllImport("user32")] static extern uint GetMenuItemID(IntPtr menu,int index);
 [DllImport("user32")] static extern uint GetMenuState(IntPtr menu,uint index,uint flags);
 [DllImport("user32")] static extern int GetMenuItemCount(IntPtr menu);
 [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr menu,uint item,System.Text.StringBuilder text,int count,uint flags);
 public static string MenuText(IntPtr popup){
  IntPtr menu=SendMessage(popup,0x1e1,IntPtr.Zero,IntPtr.Zero);
  var labels=new System.Text.StringBuilder();
  for(uint i=0;i<GetMenuItemCount(menu);i++){
   var text=new System.Text.StringBuilder(200);
   GetMenuString(menu,i,text,200,1024);
   labels.AppendLine(text.ToString());
  }
  return labels.ToString();
 }
 public static void SelectCommand(IntPtr popup,int pid,uint command){
  // MN_GETHMENU returns the native menu when UI Automation exposes no child items.
  IntPtr menu=SendMessage(popup,0x1e1,IntPtr.Zero,IntPtr.Zero);
  if(menu==IntPtr.Zero || GetMenuState(menu,command,0)==0xffffffff)throw new InvalidOperationException("Missing tray command");
  // Look up the command by ID. Disabled status lines can move it.
  for(int i=0;i<12;i++){
   if((GetMenuState(menu,command,0)&128)!=0)break;
   Post(popup,pid,256,40,1);
   System.Threading.Thread.Sleep(150);
  }
  if((GetMenuState(menu,command,0)&128)==0)throw new InvalidOperationException("Cannot select tray command");
  Post(popup,pid,256,13,1);
 }
 public static IntPtr Question(IntPtr h,int pid){
  IntPtr d=IntPtr.Zero;uint process;
  EnumThreadWindows(GetWindowThreadProcessId(h,out process),(w,s)=>{
   if(GetWindow(w,4)!=h||GetDlgItem(w,7)==IntPtr.Zero)return true;
   d=w;return false;
  },IntPtr.Zero);
  uint owner;
  if(d==h||!IsWindowVisible(d)||GetWindowThreadProcessId(d,out owner)==0||owner!=pid||
    GetDlgItem(d,6)==IntPtr.Zero||GetDlgItem(d,7)==IntPtr.Zero)return IntPtr.Zero;
  if((SendMessage(d,0x400,IntPtr.Zero,IntPtr.Zero).ToInt64()&65535)!=7)
   throw new InvalidOperationException("Exit confirmation must default to No");
  return d;
 }
 public static void Answer(IntPtr d,int pid,bool yes){Post(GetDlgItem(d,yes?6:7),pid,245,0,0);}
}
"@
function Wait-TrayState([scriptblock]$check,[string]$name){
 for($i=0;$i -lt 80;$i++){
  if($proc.HasExited){throw "Test client exited while waiting for $name"}
  if(& $check){return}
  Start-Sleep -Milliseconds 100
 }
 throw "Timeout waiting for $name"
}
function Invoke-DemoTray([switch]$Right){
 if(!$TrayMouse){
  $message=if($Right){0x205}else{0x202}
  [DemoTray]::Post($handle,$proc.Id,0x8000+71,1,$message)
  return
 }
 # Do not touch a different application's icon or fall back to a callback.
 $rootElement=[Windows.Automation.AutomationElement]::RootElement
 $byClass=[Windows.Automation.AutomationElement]::ClassNameProperty
 $byName=[Windows.Automation.AutomationElement]::NameProperty
 $children=[Windows.Automation.TreeScope]::Children
 $descendants=[Windows.Automation.TreeScope]::Descendants
 $taskbar=$rootElement.FindFirst($children,[Windows.Automation.PropertyCondition]::new($byClass,'Shell_TrayWnd'))
 $explorerId=$taskbar.Current.ProcessId
 if((Get-Process -Id $explorerId).ProcessName -ne 'explorer'){throw 'Expected Explorer taskbar'}
 $nameFilter=[Windows.Automation.PropertyCondition]::new($byName,'Outman')
 $overflowFilter=[Windows.Automation.PropertyCondition]::new($byClass,'TopLevelWindowForOverflowXamlIsland')
 for($attempt=0;$attempt -lt 30;$attempt++){
  $overflow=$rootElement.FindFirst($children,$overflowFilter)
  foreach($surface in $taskbar,$overflow){
   if(!$surface -or $surface.Current.ProcessId -ne $explorerId -or $surface.Current.IsOffscreen){continue}
   foreach($item in $surface.FindAll($descendants,$nameFilter)){
    $bounds=$item.Current.BoundingRectangle
    if($item.Current.IsOffscreen -or $bounds.IsEmpty -or $bounds.Width -le 0){continue}
    $x=[int]($bounds.Left+$bounds.Width/2)
    $y=[int]($bounds.Top+$bounds.Height/2)
    if(![DemoTray]::Hit($handle,$proc.Id,$x,$y)){continue}
    if(![DemoTray]::SetPhysicalCursorPos($x,$y)){throw 'Cannot position cursor'}
    Start-Sleep -Milliseconds 250
    $hit=[Windows.Automation.AutomationElement]::FromPoint([Windows.Point]::new($x,$y))
    # Some Windows 11 builds return only the overflow host for FromPoint.
    # Re-query the visible button at this point and require a unique match.
    if($overflow -and [Windows.Automation.Automation]::Compare($overflow,$surface) -and
       [Windows.Automation.Automation]::Compare($surface,$hit)){
     $buttons=@($surface.FindAll($descendants,[Windows.Automation.PropertyCondition]::new(
      [Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::Button)) |
      Where-Object {!$_.Current.IsOffscreen -and $_.Current.BoundingRectangle.Contains([double]$x,[double]$y)})
     if($buttons.Count -ne 1){throw "Expected one visible overflow button at cursor, got $($buttons.Count)"}
     $hit=$buttons[0]
    }
    # Explorer can expose the image inside the notification button at this point.
    $walker=[Windows.Automation.TreeWalker]::RawViewWalker
    for($depth=0;$hit -and $depth -lt 5;$depth++){
     if([Windows.Automation.Automation]::Compare($item,$hit)){break}
     if($hit.Current.ProcessId -ne $explorerId){throw 'Outman icon obscured by another process'}
     Write-Verbose "Tray hit class $($hit.Current.ClassName)"
     $hit=$walker.GetParent($hit)
    }
    if(!$hit -or ![Windows.Automation.Automation]::Compare($item,$hit)){throw 'Outman icon obscured'}
    $surfaceName=$surface.Current.ClassName
    [DemoTray]::Click($handle,$proc.Id,$x,$y,$Right.IsPresent)
    Write-Output "T20 Explorer $surfaceName mouse click, right=$($Right.IsPresent)"
    return
   }
  }
  if($attempt -eq 2 -and (!$overflow -or $overflow.Current.IsOffscreen)){
   $chevron=$taskbar.FindAll($descendants,[Windows.Automation.PropertyCondition]::new($byClass,'SystemTray.NormalButton')) |
    Where-Object {$_.Current.Name -in '显示隐藏的图标','Show hidden icons' -and !$_.Current.IsOffscreen}
   if(@($chevron).Count -ne 1){throw 'No unique notification area overflow button'}
   $chevron.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  }
  Start-Sleep -Milliseconds 150
 }
 throw 'Unable to match Outman notification area icon with test window'
}
function Test-Tray {
 if(!$TrayMouse){Test-TrayFlow;return}
 $cursor=[DemoTray+Point]::new()
 if(![DemoTray]::GetPhysicalCursorPos([ref]$cursor)){throw 'Cannot read cursor position'}
 try{Test-TrayFlow}finally{$null=[DemoTray]::SetPhysicalCursorPos($cursor.x,$cursor.y)}
}
function Get-OutmanTrayMenu {
 $null=Invoke-DemoTray -Right
 $own=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ProcessIdProperty,$proc.Id)
 $desktop=[Windows.Automation.AutomationElement]::RootElement
 for($attempt=0;$attempt -lt 30;$attempt++){
  $roots=$desktop.FindAll([Windows.Automation.TreeScope]::Children,$own)
  $menu=$roots | Where-Object {$_.Current.ClassName -eq '#32768'} | Select-Object -First 1
  if($menu){return [IntPtr]$menu.Current.NativeWindowHandle}
  Start-Sleep -Milliseconds 100
 }
 throw 'No popup menu for demo window'
}
function Test-TrayFlow {
 Open-TestWindow
 $handle=$proc.MainWindowHandle
 if(![DemoTray]::HasWindowIcons($handle)){throw 'Missing outman window icons'}
 $node=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'" | Where-Object ExecutablePath -eq (Join-Path (Split-Path $Executable) 'service/node.exe')
 if(@($node).Count -ne 1){throw 'Expected one private service'}
 $serviceProcess=Get-Process -Id $node.ProcessId
 $title='托盘测试双语文案'
 (Get-Field Goal).SetValue($title)
 $picker=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 Press-Control Start
 Wait-Evidence '写入 messages.md'
 $null=Wait-Control Allow
 if((Wait-Control BannerTitle).Current.Name -ne '需要审批'){throw 'Missing approval banner'}
 Press-Control Schedule
 $null=Wait-Control AddPlan
 Press-Control NotificationOpen
 $null=Wait-Control Allow
 Wait-TrayState { (Find-Control Deny).Current.HasKeyboardFocus } 'approval banner focus on Deny'
 if((Wait-Control Title).Current.Name -notmatch $title){throw 'Approval banner opened the wrong conversation'}
 Write-Output 'Approval notification returned to its pending conversation with focus on Deny.'
 [DemoTray]::Post($handle,$proc.Id,16,0,0)
 Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'hidden before opening approval inbox'
 $menu=Get-OutmanTrayMenu
 [DemoTray]::SelectCommand($menu,$proc.Id,4)
 Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'tray approval inbox'
 Press-Control InboxApproval
 Press-Control OverviewTask0
 $null=Wait-Control Deny
 if((Wait-Control Title).Current.Name -notmatch $title){throw 'Tray opened the wrong approval'}
 Write-Output 'Tray approval entry restored the inbox and original pending task.'
 foreach($exit in $false,$true){
  [DemoTray]::Post($handle,$proc.Id,16,0,0)
  Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'hidden window'
  if(!$exit){
   Invoke-DemoTray
   Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'restored window'
   Assert-WithinWindow Allow
   if($serviceProcess.HasExited){throw 'Service restarted after hide'}
   Write-Output 'T20 active task hidden and restored with same service and pending approval'
   [DemoTray]::Post($handle,$proc.Id,16,0,0)
   Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'hidden window'
  }
  $menu=Get-OutmanTrayMenu
  $labels=[DemoTray]::MenuText($menu)
  if($labels -notmatch '待审批 · 1' -or $labels -notmatch '活动任务 · 1'){throw "Incorrect tray state $labels"}
  [DemoTray]::SelectCommand($menu,$proc.Id,2)
  Wait-TrayState { [DemoTray]::Question($handle,$proc.Id) -ne 0 } 'exit confirmation'
  $dialog=[DemoTray]::Question($handle,$proc.Id)
  $question=[Windows.Automation.AutomationElement]::FromHandle($dialog)
  $labels=$question.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) | ForEach-Object {$_.Current.Name}
  if(($labels -join ' ') -notmatch $title){throw "Missing active task in exit question $labels"}
  [DemoTray]::Answer($dialog,$proc.Id,$exit)
  if(!$exit){
   Wait-TrayState { ![DemoTray]::IsWindowVisible($dialog) } 'dismissed confirmation'
   Invoke-DemoTray
   Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'cancelled exit'
   $null=Wait-Control Deny
   if($serviceProcess.HasExited){throw 'Service stopped on cancel'}
   Write-Output 'T20 exit lists the active task, defaults to No, cancel preserves approval'
  }
 }
 if(!$proc.WaitForExit(16000)){throw 'Desktop did not close within 16 seconds'}
 if($proc.ExitCode -ne 0){throw "Desktop exit code $($proc.ExitCode)"}
 if(!$serviceProcess.WaitForExit(5000)){throw 'Private service did not exit within 5 seconds'}
 Write-Output 'T20 explicit exit closed desktop and private service'
 Open-TestWindow
 Wait-Evidence $title
 Wait-Evidence '已取消'
 if(Find-Control Allow){throw 'Stale approval after exit'}
 Press-Control Diff
 Wait-Evidence '工作目录没有变更'
 Write-Output 'T20 cancelled task restored without a pending write or changed files'
}
