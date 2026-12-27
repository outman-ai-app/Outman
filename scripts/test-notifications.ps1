function Click-BudgetSwitch($control) {
 Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class NotificationMouseInput {
 [StructLayout(LayoutKind.Sequential)] public struct Point { public int X, Y; }
 [DllImport("user32")] public static extern bool SetForegroundWindow(IntPtr hwnd);
 [DllImport("user32")] public static extern bool GetPhysicalCursorPos(out Point point);
 [DllImport("user32")] public static extern bool SetPhysicalCursorPos(int x, int y);
 [DllImport("user32")] static extern IntPtr WindowFromPhysicalPoint(Point point);
 [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
 [DllImport("user32")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
 public static bool Click(int pid, int x, int y) {
  Point current;
  uint owner;
  if (!GetPhysicalCursorPos(out current) || current.X != x || current.Y != y ||
      GetWindowThreadProcessId(WindowFromPhysicalPoint(current), out owner) == 0 || owner != pid)
   return false;
  mouse_event(2, 0, 0, 0, UIntPtr.Zero);
  mouse_event(4, 0, 0, 0, UIntPtr.Zero);
  return true;
 }
}
'@
 $null=[NotificationMouseInput]::SetForegroundWindow($proc.MainWindowHandle)
 Assert-WithinWindow NotifyBudget
 $bounds=$control.Current.BoundingRectangle
 $x=[int]($bounds.Left+$bounds.Width/2)
 $y=[int]($bounds.Top+$bounds.Height/2)
 $original=[NotificationMouseInput+Point]::new()
 if(![NotificationMouseInput]::GetPhysicalCursorPos([ref]$original)){throw 'Cannot read mouse position'}
 try{
  if(![NotificationMouseInput]::SetPhysicalCursorPos($x,$y) -or
     ![NotificationMouseInput]::Click($proc.Id,$x,$y)){throw 'Mouse click did not target the isolated window'}
  Wait-NotificationPreference notifyBudget $true
 }finally{
  $current=[NotificationMouseInput+Point]::new()
  if([NotificationMouseInput]::GetPhysicalCursorPos([ref]$current) -and $current.X -eq $x -and $current.Y -eq $y){
   $null=[NotificationMouseInput]::SetPhysicalCursorPos($original.X,$original.Y)
  }
 }
}

function Test-Notifications {
 . "$PSScriptRoot/test-layout.ps1"
 New-Item -ItemType Directory -Path $dir -Force|Out-Null
 [IO.File]::WriteAllText((Join-Path $dir 'window.json'),'{"version":1,"notifyBudget":false}')
 function Wait-NotificationPreference([string]$key,[bool]$expected){
  $path=Join-Path $dir 'window.json'
  $actual=$null
  for($attempt=0;$attempt -lt 40;$attempt++){
   if(Test-Path $path){
    try{
     $preferences=Get-Content -LiteralPath $path -Raw|ConvertFrom-Json
     $actual=$preferences.$key
     if($actual -is [bool] -and $actual -eq $expected){return}
    }catch{}
   }
   Start-Sleep -Milliseconds 50
  }
  throw "Notification preference $key was '$actual', expected $expected"
 }
 function Assert-NoSettingsError {
  $dismiss=Find-Control DismissError
  if($dismiss -and !$dismiss.Current.IsOffscreen -and !$dismiss.Current.BoundingRectangle.IsEmpty){
   throw "Settings opened with an unexpected error banner: $((Wait-Control ErrorText).Current.Name)"
  }
 }
 function Assert-NoTestNotification {
  $dismiss=Find-Control NotificationDismiss
  if($dismiss -and !$dismiss.Current.IsOffscreen -and !$dismiss.Current.BoundingRectangle.IsEmpty){
   throw 'Test notification appeared without a button press'
  }
 }
 function Open-NotificationSettings {
  if(!(Find-Control Options)){Press-Control Sidebar}
  Press-Control Options
  $null=Wait-Control UiLanguage
  Assert-NoSettingsError
  Assert-NoTestNotification
  Press-Control Pref5
  $null=Wait-Control NotifyApproval
  Assert-NoSettingsError
  Assert-NoTestNotification
  if(Find-Control TaskHeading){throw 'Current task settings leaked into notification settings'}
 }
 function Get-NotificationSwitch([string]$id){
  $control=Wait-Control $id
  $control.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
  $control.GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 }
 function Assert-NotificationSwitch([string]$id,[bool]$expected){
  $switch=Get-NotificationSwitch $id
  if($switch.Current.ToggleState -ne $(if($expected){'On'}else{'Off'})){
   throw "Notification switch $id is $($switch.Current.ToggleState), expected enabled=$expected"
  }
 }
 Open-TestWindow
 Set-DemoSize 1000 800
 if(!(Find-Control Options)){Press-Control Sidebar}
 Press-Control Options
 Start-Sleep -Milliseconds 800
 Assert-NoSettingsError
 $navBounds=@()
 foreach($id in 'Pref0','Pref1','Pref2','Pref4','Pref3','Pref5'){
  Assert-WithinWindow $id
  $navBounds+= @{Id=$id; Rect=(Wait-Control $id).Current.BoundingRectangle}
 }
 for($i=0;$i -lt $navBounds.Count;$i++){
  for($j=$i+1;$j -lt $navBounds.Count;$j++){
   $a=$navBounds[$i].Rect
   $b=$navBounds[$j].Rect
   if(([Math]::Min($a.Right,$b.Right)-[Math]::Max($a.Left,$b.Left) -gt 2) -and
      ([Math]::Min($a.Bottom,$b.Bottom)-[Math]::Max($a.Top,$b.Top) -gt 2)){
    throw "Settings categories $($navBounds[$i].Id) and $($navBounds[$j].Id) overlap"
   }
  }
 }
 Press-Control Pref5
 $null=Wait-Control NotifyApproval
 Assert-NoSettingsError
 Assert-NoTestNotification
 if(Find-Control TaskHeading){throw 'Current task settings leaked into notification settings'}
 foreach($id in 'NotifyApproval','NotifyComplete','NotifyError','NotifyBudget','TestNotification'){
  (Wait-Control $id).GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
  Assert-WithinWindow $id
 }
 $sound=Wait-Control NotificationSound
 $sound.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
 Assert-WithinWindow NotificationSound
 Wait-Evidence '智能体正在等待你处理'
 $budgetControl=Wait-Control NotifyBudget
 $budgetControl.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
 Assert-WithinWindow NotifyBudget
 $switch=$budgetControl.GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 if($switch.Current.ToggleState -ne 'Off'){throw 'Seeded notification preference was not restored'}
 if($NotificationMouse){
  Click-BudgetSwitch $budgetControl
  Write-Output 'Mouse click on the budget switch wrote notifyBudget=true'
 }else{$switch.Toggle()}
 Wait-NotificationPreference notifyBudget $true
 for($attempt=0;$attempt -lt 20 -and $switch.Current.ToggleState -ne 'On';$attempt++){Start-Sleep -Milliseconds 50}
 if($switch.Current.ToggleState -ne 'On'){throw 'Budget switch did not turn on'}
 Press-Control Pref0
 $null=Wait-Control UiLanguage
 Press-Control Pref5
 Assert-NotificationSwitch NotifyBudget $true
 Assert-NoSettingsError
 Assert-NoTestNotification
 $otherPreferences=[ordered]@{
  NotifyApproval=@('notifyApproval',$false)
  NotifyComplete=@('notifyComplete',$false)
  NotifyError=@('notifyError',$false)
  NotificationSound=@('notifySound',$true)
 }
 foreach($id in $otherPreferences.Keys){
  $key,$expected=$otherPreferences[$id]
  Assert-NotificationSwitch $id (!$expected)
  (Get-NotificationSwitch $id).Toggle()
  Wait-NotificationPreference $key $expected
 }
 Write-Output 'All five notification switches write their new values while the settings page is open'
 Assert-NoTestNotification
 (Wait-Control TestNotification).GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()
 Press-Control TestNotification
 Wait-Evidence '测试通知'
 $bannerText=Wait-Control BannerTitle
 if($bannerText.Current.Name -ne '测试通知'){throw 'Test banner title was not rendered'}
 Press-Control NotificationDismiss
 for($i=0;$i -lt 30;$i++){
  $bannerText=Find-Control BannerTitle
  if(!$bannerText -or $bannerText.Current.IsOffscreen -or $bannerText.Current.BoundingRectangle.IsEmpty){break}
  Start-Sleep -Milliseconds 100
 }
 $bannerText=Find-Control BannerTitle
 if($bannerText -and !$bannerText.Current.IsOffscreen -and !$bannerText.Current.BoundingRectangle.IsEmpty){
  throw 'Test notification banner did not dismiss'
 }
 Close-TestWindow
 Wait-NotificationPreference notifyBudget $true
 Open-TestWindow -Local
 Open-NotificationSettings
 Assert-NotificationSwitch NotifyBudget $true
 foreach($id in $otherPreferences.Keys){
  $key,$expected=$otherPreferences[$id]
  Assert-NotificationSwitch $id $expected
 }
 $budget=Get-NotificationSwitch NotifyBudget
 $locked=[IO.File]::Open((Join-Path $dir 'window.json'),[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
 try{
  $budget.Toggle()
  Wait-Evidence '无法保存通知设置'
  Assert-NotificationSwitch NotifyBudget $true
  Wait-NotificationPreference notifyBudget $true
  $log=Get-Content -LiteralPath (Join-Path $dir 'startup.log') -Raw
  if($log -notmatch 'Cannot replace window preferences HRESULT=0x8007[0-9a-f]+'){
   throw 'Preference write failure was not diagnosed'
  }
 }finally{$locked.Dispose()}
 (Get-NotificationSwitch NotifyBudget).Toggle()
 Wait-NotificationPreference notifyBudget $false
 Assert-NotificationSwitch NotifyBudget $false
 Assert-NoSettingsError
 Close-TestWindow
 Wait-NotificationPreference notifyBudget $false
 Open-TestWindow -Local
 Open-NotificationSettings
 Assert-NotificationSwitch NotifyBudget $false
 Write-Output 'Notification layout, immediate writes, both budget states across restart, write failure and retry, and test banner passed.'
 Close-TestWindow
}
