# Exercise the shell callbacks on our isolated demo HWND. Never send global keystrokes.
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
 public static void ExitMenu(IntPtr popup,int pid){
  // MN_GETHMENU returns the native menu when UI Automation exposes no child items.
  IntPtr menu=SendMessage(popup,0x1e1,IntPtr.Zero,IntPtr.Zero);
  if(menu==IntPtr.Zero||GetMenuItemID(menu,1)!=2)throw new InvalidOperationException("Missing Exit menu command");
  // Only press Enter when Exit is highlighted (MF_BYPOSITION, MF_HILITE).
  for(int i=0;i<5;i++){
   if(GetMenuState(menu,1,1024)==128)break;
   Post(popup,pid,256,40,1);
   System.Threading.Thread.Sleep(150);
  }
  if(GetMenuState(menu,1,1024)!=128)throw new InvalidOperationException("Cannot select Exit: "+GetMenuState(menu,0,1024)+"/"+GetMenuState(menu,1,1024));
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
function Test-Tray {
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
 $callback=0x8000+71
 foreach($exit in $false,$true){
  [DemoTray]::Post($handle,$proc.Id,16,0,0)
  Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'hidden window'
  if(!$exit){
   [DemoTray]::Post($handle,$proc.Id,$callback,1,0x202)
   Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'restored window'
   Assert-WithinWindow Allow
   if($serviceProcess.HasExited){throw 'Service restarted after hide'}
   Write-Output 'T20 active task hidden and restored with same service and pending approval'
   [DemoTray]::Post($handle,$proc.Id,16,0,0)
   Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'hidden window'
  }
  [DemoTray]::Post($handle,$proc.Id,$callback,1,0x205)
  $own=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ProcessIdProperty,$proc.Id)
  $desktop=[Windows.Automation.AutomationElement]::RootElement
  $menu=$null
  for($attempt=0;$attempt -lt 30;$attempt++){
   $roots=$desktop.FindAll([Windows.Automation.TreeScope]::Children,$own)
   $menu=$roots | Where-Object {$_.Current.ClassName -eq '#32768'} | Select-Object -First 1
   if($menu){break}
   Start-Sleep -Milliseconds 100
  }
  if(!$menu){throw 'No popup menu for demo window'}
  [DemoTray]::ExitMenu($menu.Current.NativeWindowHandle,$proc.Id)
  Wait-TrayState { [DemoTray]::Question($handle,$proc.Id) -ne 0 } 'exit confirmation'
  $dialog=[DemoTray]::Question($handle,$proc.Id)
  $question=[Windows.Automation.AutomationElement]::FromHandle($dialog)
  $labels=$question.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) | ForEach-Object {$_.Current.Name}
  if(($labels -join ' ') -notmatch $title){throw "Missing active task in exit question $labels"}
  [DemoTray]::Answer($dialog,$proc.Id,$exit)
  if(!$exit){
   Wait-TrayState { ![DemoTray]::IsWindowVisible($dialog) } 'dismissed confirmation'
   [DemoTray]::Post($handle,$proc.Id,$callback,1,0x202)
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
