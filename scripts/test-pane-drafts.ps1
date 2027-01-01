function Test-PaneDrafts {
 . "$PSScriptRoot/test-layout.ps1"
 function Trace-PaneFocus([string]$stage){
  $front=[DemoLayout]::ForegroundThread($proc.MainWindowHandle)
  Write-Output "$stage foreground thread = $front, editor focused = $((Wait-Control Goal).Current.HasKeyboardFocus)"
 }
 $si=[Diagnostics.ProcessStartInfo]::new((Get-Command node.exe).Source)
 $si.ArgumentList.Add("$root/tests/fixtures/pane-drafts.mjs")
 $si.ArgumentList.Add($testId)
 $si.UseShellExecute=$false
 $si.CreateNoWindow=$true
 $si.RedirectStandardInput=$true
 $server=[Diagnostics.Process]::Start($si)
 function Wait-PaneEvent([string]$name){
  for($i=0;$i -lt 150;$i++){
   if($server.HasExited){throw "Local test endpoint exited before $name"}
   if(Test-Path "$dir/mixed"){throw 'Mismatched model, message or provider'}
   if(Test-Path "$dir/$name"){return}
   Start-Sleep -Milliseconds 100
  }
  throw "Missing endpoint event $name"
 }
 function Send-PaneDraft {
  (Wait-Control Goal).SetFocus()
  Assert-DemoFocus Goal
  if(![DemoLayout]::ShiftEnter($proc.MainWindowHandle,$proc.Id)){throw 'Could not send focused draft'}
 }
 function Pick-PaneOption([string]$id,[string]$value){
  $picker=(Wait-Control $id).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $picker.Expand()
  (Wait-Control $value -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
  (Wait-Control Goal).SetFocus()
 }
 function Assert-PaneDraft([string]$name,[string]$model,[string]$text){
  $channel=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()
  $actual=(Get-Field ComposerModel).Current.Value
  if($channel.Count -ne 1 -or $channel[0].Current.Name -ne $name -or $actual -ne $model){
   throw "Expected $name / $model, got $($channel[0].Current.Name) / $actual"
  }
  Assert-Goal ('^'+[regex]::Escape($text)+'$')
 }
 function Open-PaneTask([string]$name){
  $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
  $rows=(Wait-Control Tasks).FindAll([Windows.Automation.TreeScope]::Descendants,$filter)
  $row=$rows|Where-Object {$_.Current.Name -like "*$name*"}|Select-Object -First 1
  if(!$row){throw "Cannot find task $name in $($rows.Current.Name)"}
  $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  for($i=0;$i -lt 40;$i++){
   if((Wait-Control Title).Current.Name -eq $name){return}
   Start-Sleep -Milliseconds 75
  }
  throw "Cannot select $name"
 }
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  Wait-PaneEvent ready
  Open-TestWindow -Local
  Set-DemoSize 1440 810
  Open-PaneTask '运费实现'
  Assert-PaneDraft '开发渠道' primary-default ''
  Press-Control Split
  Pick-PaneOption ComposerModel primary-next
  (Get-Field Goal).SetValue('仅核对计费规则')
  Open-PaneTask '使用说明'
  Assert-PaneDraft '文档渠道' secondary-default ''
  Wait-Evidence '下轮 · 开发渠道 · primary-next'
  Wait-Evidence '有草稿'
  if((Wait-Control OtherState).Current.Name -match '草稿.*草稿'){throw 'Repeated draft label'}
  Pick-PaneOption ComposerChannel '开发渠道'
  Pick-PaneOption ComposerModel 'gpt-6.3-astra'
  Press-Control RunOptions
  Press-Control Effort3
  (Get-Field Goal).SetValue('仅核对文档示例')
  Press-Control SwitchPane
  Assert-PaneDraft '开发渠道' primary-next '仅核对计费规则'
  Press-Control RefreshModels
  Wait-PaneEvent querying
  Press-Control SwitchPane
  Assert-PaneDraft '开发渠道' 'gpt-6.3-astra' '仅核对文档示例'
  $server.StandardInput.WriteLine('release')
  $null=Wait-Control RefreshModels
  if(Find-Control ModelFeedback){throw 'Model result shown in another pane'}
  $null=Wait-Control '思考强度 · 高' -ByName
  Pick-PaneOption ComposerChannel '文档渠道'
  Pick-PaneOption ComposerModel secondary-next
  Assert-PaneDraft '文档渠道' secondary-next '仅核对文档示例'
  (Wait-Control Goal).SetFocus()
  Save-LayoutShot pane-models
  Set-DemoSize 480 420
  (Get-Field Goal).SetValue(('补充资料需要核对。'*90))
  Start-Sleep -Milliseconds 250
  Save-LayoutShot pane-minimum
  if((Wait-Control Flow).Current.BoundingRectangle.Height -lt 38){throw 'Long draft hides the conversation'}
  foreach($id in 'Split','CompactSwitch','ComposerChannel','ComposerModel','RefreshModels','Send','Goal'){Assert-WithinWindow $id}
  Press-Control CompactSwitch
  Assert-PaneDraft '开发渠道' primary-next '仅核对计费规则'
  Press-Control CompactSwitch
  Assert-PaneDraft '文档渠道' secondary-next ('补充资料需要核对。'*90)
  (Get-Field Goal).SetValue('仅核对文档示例')
  Write-Output 'Independent provider, model, reasoning and message survived delayed model discovery'
  Set-DemoSize 480 640
  foreach($id in 'Split','CompactSwitch','ComposerChannel','ComposerModel','RefreshModels','Send'){Assert-WithinWindow $id}
  if((Find-Control SwitchPane) -or (Wait-Control CompactSwitch).Current.Name -notmatch '运费实现.*primary-next'){throw 'Missing compact peer'}
  Save-LayoutShot pane-compact
  Press-Control CompactSwitch
  Assert-PaneDraft '开发渠道' primary-next '仅核对计费规则'
  if((Wait-Control CompactSwitch).Current.Name -notmatch '使用说明.*secondary-next'){throw 'Missing second draft'}
  Send-PaneDraft
  Wait-PaneEvent sent-primary
  Trace-PaneFocus 'primary request received'
  Press-Control CompactSwitch
  Assert-PaneDraft '文档渠道' secondary-next '仅核对文档示例'
  Send-PaneDraft
  Wait-PaneEvent both
  Trace-PaneFocus 'both requests received'
  Wait-Evidence 'local-ok'
  Wait-Evidence '待验收'
  Trace-PaneFocus 'response visible'
  Assert-DemoFocus Goal
  Assert-PaneDraft '文档渠道' secondary-next ''
  Set-DemoSize 1440 810
  $null=Wait-Control SwitchPane
  Press-Control SwitchPane
  Assert-PaneDraft '开发渠道' primary-next ''
  $null=Wait-Control Accept
  Wait-Evidence 'local-ok'
  Write-Output '480px switch, overlapping Codex requests to two loopback endpoints, correct target models and cleared drafts passed'
 }finally{
  $null=[DemoLayout]::SetThreadDpiAwarenessContext($old)
  $server.StandardInput.Close()
  if(!$server.WaitForExit(4000)){$server.Kill()}
 }
}
