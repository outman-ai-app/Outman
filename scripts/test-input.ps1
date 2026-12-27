# Only post to the test window's own focused HWND. Leave the desktop input queue alone.
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class TestWindowKeys {
 [StructLayout(LayoutKind.Sequential)] struct Info { public int size, flags;public IntPtr active,focus,capture,menu,move,caret;public int l,t,r,b;}
 [DllImport("user32")] static extern bool GetGUIThreadInfo(uint thread,ref Info info);
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
 [DllImport("user32")] static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr key,IntPtr data);
 [DllImport("user32")] static extern uint MapVirtualKey(uint key,uint mode);
 public static bool Press(IntPtr app,int key){
  Info i=new Info(); i.size=Marshal.SizeOf(i);uint pid,owner;
  var thread=GetWindowThreadProcessId(app,out pid);
  if(thread==0)return false;
  // WinUI focus may settle after SetFocus returns. Wait only before posting the first key.
  for(int n=0;n<40;n++){
   if(!GetGUIThreadInfo(thread,ref i))return false;
   if(i.focus!=IntPtr.Zero)break;
   System.Threading.Thread.Sleep(50);
  }
  if(i.focus==IntPtr.Zero||GetWindowThreadProcessId(i.focus,out owner)!=thread||owner!=pid)return false;
  int data=((int)MapVirtualKey((uint)key,0)<<16)|1;
  return PostMessage(i.focus,256,(IntPtr)key,(IntPtr)data)&&PostMessage(i.focus,257,(IntPtr)key,(IntPtr)(data|unchecked((int)0xc0000000)));
 }
}
"@
function Press-Key([int]$k){
 if($k -notin 9,13,27,32,36,37,38,39,40 -or ![TestWindowKeys]::Press($proc.MainWindowHandle,$k)){throw "No focused test control for key $k"}
 Start-Sleep -Milliseconds 200
}
function Get-ScrollView([string]$key){
 (Wait-Control $key).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
}
function Assert-Scroll([string]$key,[bool]$bottom){
 $scroll=Get-ScrollView $key
 for($i=0;$i -lt 60;$i++){
  $position=$scroll.Current.VerticalScrollPercent
  if(($bottom -and $position -gt 98) -or (!$bottom -and $position -ge 0 -and $position -lt 2)){return}
  Start-Sleep -Milliseconds 100
 }
 throw "$key scroll = $position, expected bottom = $bottom"
}
function Test-TerminalNavigation {
 Press-Control Console
 $line=Wait-Control Line
 $inputBox=Get-Field Line
 $inputBox.SetValue('for /L %i in (1,1,140) do @echo log-row-%i')
 $line.SetFocus()
 Press-Key 13
 Wait-Evidence 'log-row-140'
 Assert-Scroll LogView $true
 (Get-ScrollView LogView).SetScrollPercent(-1,0)
 $null=Wait-Control LogLatest
 $inputBox.SetValue('echo latest-marker')
 Press-Control Enter
 Wait-Evidence 'latest-marker'
 Assert-Scroll LogView $false
 Press-Control LogLatest
 Assert-Scroll LogView $true
 Press-Control EndShell; $null=Wait-Control Repair
 Press-Control New
 $search=Wait-Control Search
 (Get-Field Search).SetValue('计费')
 $search.SetFocus()
 Press-Key 40
 Press-Key 13
 $null=Wait-Control Repair
 $search.SetFocus()
 Press-Key 27
 if((Get-Field Search).Current.Value){throw 'Esc did not clear the search query'}
 Write-Output 'T17 scoped Enter, search navigation, Esc, terminal follow, read history and jump to latest'
}
