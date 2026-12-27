function Test-General {
 . "$PSScriptRoot/test-layout.ps1"
 . "$PSScriptRoot/test-tray.ps1"
 function Read-Preference { Get-Content -LiteralPath "$dir/window.json" -Raw | ConvertFrom-Json }
 function Toggle-Option([string]$key,[bool]$expected) {
  $switch=(Wait-Control $key).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
  if(($switch.Current.ToggleState -eq 'On') -eq $expected){throw "Unexpected initial value $key"}
  $switch.Toggle()
  for($i=0;$i -lt 25;$i++){
   Start-Sleep -Milliseconds 100
   if(($switch.Current.ToggleState -eq 'On') -eq $expected){return}
  }
  throw "Did not toggle $key"
 }
 function Open-GeneralTask([string]$name) {
  $title=Find-Control Title
  if($title -and $title.Current.Name -eq $name){return}
  $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
  $list=Find-Control Tasks
  if(!$list){
   if(!(Find-Control Overview)){Press-Control Sidebar}
   Press-Control Overview
   if(!(Find-Control Tasks)){Press-Control ToggleHistory}
   $list=Wait-Control Tasks
   $rows=$list.FindAll([Windows.Automation.TreeScope]::Descendants,$filter)
   Write-Output ("Recent task items: " + (($rows|ForEach-Object {$_.Current.Name}) -join ' | '))
   $row=$rows|Where-Object {$_.Current.Name -like "*$name*"}|Select-Object -First 1
   if(!$row){$visible=$rows|ForEach-Object {$_.Current.Name};throw "Task '$name' not found in recent list. Found: $($visible -join ', ')"}
   try{$row.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()}catch{
    $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
   }
   Wait-TrayState { (Find-Control Title).Current.Name -eq $name } "selected $name"
   return
  }
  $rows=$list.FindAll([Windows.Automation.TreeScope]::Descendants,$filter)
  if($rows.Count -eq 0){
   $noTasks=Find-Control NoTasks
   $errorText=Find-Control ErrorText
   throw "Fixture tasks did not reach the list. Empty state=$($noTasks.Current.Name). Error=$($errorText.Current.Name)"
  }
  $row=$rows|Where-Object {$_.Current.Name -like "*$name*"}|Select-Object -First 1
  $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  Wait-TrayState { (Find-Control Title).Current.Name -eq $name } "selected $name"
 }
 function Topmost { ([DemoLayout]::GetWindowLong($proc.MainWindowHandle,-20) -band 8) -ne 0 }
 function Fixture([string]$mode) {
  node "$root/tests/fixtures/general.mjs" $testId $mode
  if($LASTEXITCODE){throw "Failed to create fixture $mode"}
 }
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  Fixture ''
  Open-TestWindow -Local
  Set-DemoSize 1000 800
  $null=Wait-Control SwitchPane
  if((Wait-Control Title).Current.Name -ne '开发' -or (Wait-Control SwitchPane).Current.Name -notmatch '说明'){
   throw 'Isolated task fixture did not restore both pane titles'
  }
  if(!(Find-Control Options)){Press-Control Sidebar}
  Press-Control Options
  $null=Wait-Control UiLanguage
  Save-LayoutShot general-settings
  foreach($id in 'UiLanguage','StartAtLogin','RestoreSessions','ContinueUpdate','StayOnTop','CloseAction','ConfirmExit'){
   $control=Wait-Control $id
   try{$control.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView()}catch{}
   Assert-WithinWindow $id
  }
  Write-Output 'General settings visible'
  Toggle-Option StartAtLogin $true
  $path=Join-Path $dir 'TestStartup/Outman.lnk'
  if(!(Test-Path -LiteralPath $path)){throw 'Missing isolated startup shortcut'}
  $link=(New-Object -ComObject WScript.Shell).CreateShortcut($path)
  if($link.TargetPath -ne $Executable -or $link.Arguments){throw 'Wrong shortcut target'}
  Toggle-Option StayOnTop $true
  if(!(Topmost)){throw 'Not actually topmost'}
  Toggle-Option ConfirmExit $false
  Toggle-Option ContinueUpdate $false
  Select-Setting UiLanguage English
  Wait-Evidence 'Appearance'
  Press-Control SetDark
  (Get-ScrollView Settings).SetScrollPercent(-1,0)
  Save-LayoutShot general-dark
  Select-Setting UiLanguage 简体中文
  Wait-Evidence '工作区外观'
  Press-Control SetLight
  Press-Control Done
  # A restored details pane hides the status rail below 1030 logical pixels.
  Set-DemoSize 1300 810
  Close-TestWindow
  $pref=Read-Preference
  if(!$pref.topmost -or !$pref.restoreSessions -or $pref.confirmExit -or $pref.continueOnUpdate -or !$pref.pinnedId){throw 'Preferences not saved'}
  Open-TestWindow -Local
  $restoredTitle=(Wait-Control Title).Current.Name
  $restoredPeer=(Wait-Control SwitchPane).Current.Name
  if(!(Topmost) -or $restoredTitle -ne '开发' -or $restoredPeer -notmatch '说明'){
   throw "Topmost or split restore failed. Topmost=$(Topmost), primary=$restoredTitle, peer=$restoredPeer"
  }
  Write-Output 'Language, theme, split restore, isolated startup link and topmost passed'
  Press-Control Options
  Toggle-Option StartAtLogin $false
  if(Test-Path -LiteralPath $path){throw 'Shortcut still exists'}
  Toggle-Option ConfirmExit $true
  Toggle-Option ContinueUpdate $true
  (Wait-Control Pref0).SetFocus()
  if(![DemoLayout]::ToggleTop($proc.MainWindowHandle,$proc.Id)){throw 'Cannot focus window'}
  Wait-TrayState { !(Topmost) } 'Ctrl+Shift+P topmost off'
  Press-DemoCtrl 70
  $search=Wait-Control SettingsSearch
  $focused=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::HasKeyboardFocusProperty,$true)
  $edit=$null
  for($i=0;$i -lt 20 -and !$edit;$i++){
   $edit=$search.FindFirst([Windows.Automation.TreeScope]::Descendants,$focused)
   if(!$edit){Start-Sleep -Milliseconds 100}
  }
  if(!$edit){throw 'Ctrl+F did not focus the settings search input'}
  $edit.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).SetValue('置顶')
  Press-Key 13
  Assert-DemoFocus StayOnTop
  Write-Output 'Ctrl+Shift+P, Ctrl+F and option search passed'
  Select-Setting CloseAction '隐藏到通知区域'
  $handle=$proc.MainWindowHandle
  [DemoTray]::Post($handle,$proc.Id,16,0,0)
  Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'idle hide'
  Invoke-DemoTray
  Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'idle restore'
  Select-Setting CloseAction '退出 Outman'
  Toggle-Option RestoreSessions $false
  if((Find-Control ContinueUpdate).Current.IsEnabled){throw 'Resume without restore enabled'}
  Set-DemoSize 480 740
  (Get-ScrollView Settings).SetScrollPercent(-1,0)
  Save-LayoutShot general-narrow
  Assert-WithinWindow UiLanguage
  Assert-WithinWindow RestoreSessions
  Set-DemoSize 1300 810
  Close-TestWindow
  $pref=Read-Preference
  if($pref.taskId -or $pref.pinnedId -or $pref.closeAction -ne 'exit'){throw 'Disabled restore still persisted a task'}
  Open-TestWindow -Local
  $start=Find-Control Start
  if(!$start -or $start.Current.IsOffscreen -or $start.Current.BoundingRectangle.IsEmpty){
   throw 'New conversation composer was not shown when session restore was disabled'
  }
  if($start.Current.IsEnabled){throw 'Empty new conversation can be submitted'}
  if((Find-Control Send) -or (Find-Control SwitchPane)){throw 'Last task restored when disabled'}
  Close-TestWindow
  Write-Output 'Close to tray when idle, restore, narrow layout, direct exit and restore disabled passed'
  foreach($mode in 'running','disabled','approval'){
   Fixture $mode
   Open-TestWindow -Local
   Wait-Evidence '已中断'
   if($mode -eq 'running'){Assert-Goal '请先核对上次的进展'}else{Assert-Goal '^$'}
   if((Find-Control Allow) -or (Find-Control Stop)){throw 'Unexpected replay'}
   Close-TestWindow
  }
  Write-Output 'Changed build with an interrupted run staged a draft only, disabled and pending approval skipped'
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}
