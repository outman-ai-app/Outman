Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class TestPicker {
 delegate bool EnumProc(IntPtr h,IntPtr p);
 [DllImport("user32")] static extern bool EnumThreadWindows(uint id,EnumProc callback,IntPtr p);
 [DllImport("user32")] static extern bool EnumChildWindows(IntPtr h,EnumProc callback,IntPtr p);
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 [DllImport("user32")] static extern int GetClassName(IntPtr h,StringBuilder name,int length);
 [DllImport("user32")] static extern int GetDlgCtrlID(IntPtr h);
 [DllImport("user32")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32")] static extern bool IsWindowEnabled(IntPtr h);
 [DllImport("user32")] static extern bool PostMessage(IntPtr h,int msg,IntPtr w,IntPtr l);
 [DllImport("user32",CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h,int msg,IntPtr w,string text,uint flags,uint ms,out IntPtr result);
 [DllImport("user32",CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h,int msg,IntPtr w,StringBuilder text,uint flags,uint ms,out IntPtr result);
 static string Class(IntPtr h){var name=new StringBuilder(256);GetClassName(h,name,256);return name.ToString();}
 public static IntPtr Find(IntPtr host){
   uint pid;
   IntPtr result=IntPtr.Zero;
   EnumThreadWindows(GetWindowThreadProcessId(host,out pid),(h,p)=>{
     if(IsWindowVisible(h)&&Class(h)=="#32770"){result=h;return false;}return true;
   },IntPtr.Zero);
   return result;
 }
 public static IntPtr Child(IntPtr host,string cls,int id){
   IntPtr result=IntPtr.Zero;
   EnumChildWindows(host,(h,p)=>{
     if(IsWindowVisible(h)&&GetDlgCtrlID(h)==id&&Class(h)==cls){result=h;return false;}return true;
   },IntPtr.Zero);
   return result;
 }
 public static void Close(IntPtr dialog){PostMessage(dialog,16,IntPtr.Zero,IntPtr.Zero);}
 public static bool Choose(IntPtr dialog,int id){
   if(id!=6 && id!=7)return false;
   var button=Child(dialog,"Button",id);
   return button!=IntPtr.Zero && IsWindowEnabled(button) && PostMessage(button,245,IntPtr.Zero,IntPtr.Zero);
 }
 public static bool Submit(IntPtr dialog,string file){
   var input=Child(dialog,"Edit",1148);
   if(input==IntPtr.Zero)input=Child(dialog,"Edit",1001);
   if(input==IntPtr.Zero)input=Child(dialog,"Edit",1152); // Folder picker
   var button=Child(dialog,"Button",1);
   IntPtr result;
   if(input==IntPtr.Zero||button==IntPtr.Zero||!IsWindowEnabled(input))return false;
   if(SendMessageTimeout(input,12,IntPtr.Zero,file,2,2000,out result)==IntPtr.Zero||result==IntPtr.Zero)return false;
   var value=new StringBuilder(file.Length+2);
   if(SendMessageTimeout(input,13,(IntPtr)value.Capacity,value,2,2000,out result)==IntPtr.Zero || value.ToString()!=file)return false;
   return PostMessage(button,245,IntPtr.Zero,IntPtr.Zero);
 }
}
'@
function Invoke-TestPicker([string]$key,[string]$filename){
 $path=Join-Path $dir $filename
 $folderPicker=$key -in 'Open','Choose'
 if($folderPicker -and !(Test-Path -LiteralPath $path -PathType Container)){throw 'Test folder missing'}
 if(!$folderPicker -and $key -ne 'ImportFile' -and (Test-Path -LiteralPath $path)){throw 'Test output already exists'}
 # The cached process handle can refer to an earlier popup. Use the same UIA root
 # as the rest of the test, and wait for the page to expose its enabled action.
 $pattern=$window.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern)
 if($pattern.Current.WindowVisualState -eq 'Minimized'){
  $pattern.SetWindowVisualState([Windows.Automation.WindowVisualState]::Normal)
 }
 $null=Wait-Control $key
 $hostWindow=[IntPtr]$window.Current.NativeWindowHandle
 if(!$hostWindow -or $window.Current.ProcessId -ne $proc.Id){throw "Missing test window for $key"}
 # Invoke may block until the modal dialog closes. Only address this test window's UI thread.
 $job=Start-ThreadJob -ArgumentList ($hostWindow.ToInt64()),$key -ScriptBlock {
  param($handle,$id)
  $ErrorActionPreference='Stop'
  Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
  $win=[Windows.Automation.AutomationElement]::FromHandle([IntPtr]$handle)
  $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::AutomationIdProperty,$id)
  for($i=0;$i -lt 40;$i++){
   $ctrl=$win.FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
   if($ctrl -and $ctrl.Current.IsEnabled){
    $ctrl.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    return
   }
   Start-Sleep -Milliseconds 100
  }
  throw "Picker action $id unavailable"
 }
 $d=[IntPtr]::Zero
 try{
  $submitted=$false
  for($i=0;$i -lt 100;$i++){
   Start-Sleep -Milliseconds 120
   if($job.State -eq 'Failed'){break}
   $d=[TestPicker]::Find($hostWindow)
   if($d -eq [IntPtr]::Zero){if($submitted){break};continue}
   if(!$submitted){
    Start-Sleep -Milliseconds 350
    $submitted=[TestPicker]::Submit($d,$path)
   }
  }
  if(!$submitted -or $d -ne [IntPtr]::Zero){throw "Could not complete $key file picker"}
 }finally{
  if($d -ne [IntPtr]::Zero){[TestPicker]::Close($d)}
  # Receive by object. Thread jobs can already be detached from the job repository.
  try{Receive-Job -Job $job -Wait}
  finally{Get-Job | Where-Object InstanceId -eq $job.InstanceId | Remove-Job -Force}
 }
 if($folderPicker){return}
 # Markdown export opens the picker after a service request. The dialog can close before the writer flushes.
 for($i=0;$i -lt 50;$i++){
  if((Test-Path -LiteralPath $path) -and (Get-Item -LiteralPath $path).Length){return}
  Start-Sleep -Milliseconds 100
 }
 throw "Missing $filename"
}
