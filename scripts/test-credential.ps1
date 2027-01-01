# Opt-in smoke test with an empty repository. Only the native broker handles real keys.
function Read-SmokeState {
 $result = & node "$root/tests/fixtures/codex-smoke.mjs" $testId state $profileType
 if($LASTEXITCODE){throw 'Cannot verify disposable workspace'}
 $result|ConvertFrom-Json
}
function Wait-SmokeTurn([int]$count){
 for($i=0;$i -lt 150;$i++){
  if($proc.HasExited){throw 'Test window closed'}
  $result=Read-SmokeState
  if($result.count -gt $count){throw 'Unexpected additional turn'}
  if($result.count -eq $count -and $result.status -notin 'queued','running','verifying'){return $result}
  Start-Sleep -Milliseconds 750
 }
 throw 'Timed out waiting for Codex'
}
function Test-CredentialFlow {
 if($ChatOnly -and !$AllowPaidCodeProxy){throw 'For local chat tests use -ChatOnly alone'}
 $smokeProfile=if($AllowPaidCodeProxy){Join-Path ([IO.Path]::GetTempPath()) "Outman-smoke-$testId"}else{$dir}
 if(Test-Path -LiteralPath $smokeProfile){throw 'Profile already exists'}
 $server=$null
 try{
  if($AllowPaidCodeProxy){
   $base='https://codeproxy.dev/v1'
   $source=$profileType=if($ChatOnly){'paid-chat'}else{'paid-codeproxy'}
  }else{
   $profileType='loopback'
   $si=[Diagnostics.ProcessStartInfo]::new((Get-Command node.exe).Source)
   $si.ArgumentList.Add("$root/tests/fixtures/codex-smoke-loopback.mjs")
   $si.CreateNoWindow=$true
   $si.UseShellExecute=$false
   $si.RedirectStandardInput=$true
   $si.RedirectStandardOutput=$true
   $server=[Diagnostics.Process]::Start($si)
   $sample=$server.StandardOutput.ReadLine()|ConvertFrom-Json
   $source=$base=$sample.base
   if($base -notmatch '^http://127\.0\.0\.1:\d+/v1$'){throw 'Invalid loopback fixture'}
  }
  node "$root/tests/fixtures/codex-smoke.mjs" $testId prepare $source
  if($LASTEXITCODE){throw 'Test workspace setup failed'}
  Open-TestWindow -Local
  if($ChatOnly){
   $null=Wait-Control ChatLabel
   $null=Wait-Control '思考强度 · 自动' -ByName
   if((Get-Field ComposerModel).Current.Value -cne 'gpt-6.3-astra' -or (Read-SmokeState).count -ne 0 -or (Find-Control FastIndicator)){throw 'Unexpected model, history or speed'}
   Press-Control RunOptions
   foreach($i in 0..7){$null=Wait-Control "Effort$i"}
   Press-Control Effort0
   (Get-Field Goal).SetValue('你好')
   Press-Control Start
   $chat=Wait-SmokeTurn 1
   Write-Output ($chat|Select-Object status,error,count,usage,defaultSpeed,chatReply|ConvertTo-Json -Compress -Depth 6)
   if($chat.status -ne 'answered' -or !$chat.defaultSpeed -or !$chat.chatReply){throw 'Chat did not complete'}
   Wait-Evidence '已回复'
   Write-Output 'One plain chat completed with a nonempty reply'
   return
  }
  Press-Control Options
  Press-Control Pref4
  Edit-SavedProvider Smoke
  if(!$AllowPaidCodeProxy){
   (Get-Field Secret).SetValue($sample.marker)
   Press-Control AddChannel
   Wait-Evidence '密钥仅在本次运行中可用'
  }else{
   Wait-Evidence '已保存在 Windows 凭据管理器'
   Press-Control CloseChannel
   Press-Control Done
   Close-TestWindow
   Open-TestWindow -Local
   Press-Control Options
   Press-Control Pref4
   Edit-SavedProvider Smoke
   Wait-Evidence '已保存在 Windows 凭据管理器'
   Write-Output 'Saved channel verified across two Outman processes'
   Press-Control CloseChannel
  }
  Press-Control Done
  Press-Control New
  $picker=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $picker.Expand()
  (Wait-Control Smoke -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
  if((Get-Field ComposerModel).Current.Value -cne 'gpt-6.3-astra'){throw 'Model mismatch'}
  $null=Wait-Control '权限模式 · 工作区访问' -ByName
  $null=Wait-Control '思考强度 · 自动' -ByName
  $marker='OUTMAN-'+$testId.Substring(0,8)
  $first="In this empty test worktree use apply_patch once to create outman-smoke.txt with the single line $marker. No other actions, no subagents. Reply only OK."
  if($ScheduleSmoke){
   Press-Control Schedule
   Press-Control AddPlan
   (Get-Field PlanName).SetValue('隔离渠道测试')
   (Get-Field PlanGoal).SetValue($first)
   Press-Control Freq2
   (Wait-Control PlanScope1).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
   $allow=(Wait-Control PlanAllowChannel).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
   if($allow.Current.ToggleState -ne 'Off'){throw 'Plan preauthorized the test provider'}
   (Wait-Control PlanEnabled).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
   Press-Control SavePlan
   Wait-Evidence '请先允许此计划使用所选渠道的凭据'
   (Wait-Control PlanEnabled).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
   $allow.Toggle()
   Press-Control SavePlan
   Press-Control EditPlan0
   Press-Control PlanRunNow
   Wait-Evidence '运行可能产生模型费用'
   Press-Control CloseButton
   for($i=0;$i -lt 60;$i++){
    if(!(Find-Control CloseButton) -and (Find-Control PlanRunNow).Current.IsEnabled){break}
    Start-Sleep -Milliseconds 50
   }
   if($i -eq 60){throw 'The first confirmation dialog did not close'}
   if((Read-SmokeState).count -ne 0){throw 'Cancelled schedule sent a request'}
   Press-Control PlanRunNow
   Wait-Evidence '运行可能产生模型费用'
   Press-Control PrimaryButton
   $one=Wait-SmokeTurn 1
   if($one.status -ne 'needs_review' -or !$one.written -or !$one.change -or !$one.isolated){throw "Loopback scheduled turn failed: $($one.status) $($one.error)"}
   $null=Wait-Control ScheduledRun1
   Wait-Evidence '待验收'
   $saved=(Get-Content "$dir/drafts.json" -Raw|ConvertFrom-Json).items[0]
   if($saved.enabled -or $saved.lastMinute -or !$saved.allowChannel -or $saved.submittedTask -ne $one.task){throw 'Manual run changed timer or lost target'}
   $server.StandardInput.WriteLine('count')
   if($server.StandardOutput.ReadLine() -ne '2'){throw 'Unexpected scheduled call count'}
   Press-Control ScheduledRun1
   Wait-Evidence 'local-verified'
   $null=Wait-Control Accept
   Write-Output 'Loopback schedule verified consent, cancellation, isolated write, two local requests, unchanged paused timer and history navigation.'
   return
  }
  (Get-Field Goal).SetValue($first)
  Press-Control Start
  $one=Wait-SmokeTurn 1
  Write-Output ($one|Select-Object status,error,written,change,calls,usage,isolated,defaultSpeed|ConvertTo-Json -Compress -Depth 6)
  if($one.status -ne 'needs_review' -or !$one.defaultSpeed -or !$one.isolated){throw 'First authorized turn did not complete in its isolated profile'}
  if($server){
   $server.StandardInput.WriteLine('count')
   if($server.StandardOutput.ReadLine() -ne '2'){throw 'Expected one tool call and completion'}
   Wait-Evidence 'local-verified'
   if($one.usage[0].units.input -ne 22 -or $one.usage[0].micros -ne 58 -or $one.usage[0].estimated){throw 'Unexpected usage or charge'}
   Write-Output 'Loopback verified both charges with the test credential'
  }
  if(!$one.written -or !$one.change){throw 'Created file or diff not confirmed'}
  $null=Wait-Control Accept
  Press-Control Diff
  $null=Wait-Control DiffFile0
  Press-Control DiffMode
  Wait-Evidence $marker
  Press-Control Checks
  if($server){
   Press-Control Accept
   $null=Wait-Control ReviewNotes
   Press-Control PrimaryButton
   Wait-Evidence '人工已通过'
   if(Find-Control '未填写意见' -ByName){throw 'Empty feedback rendered'}
   $selection=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()
   if($selection.Count -ne 1 -or $selection[0].Current.Name -ne 'Smoke' -or
      (Get-Field ComposerModel).Current.Value -ne 'gpt-6.3-astra'){throw 'Cannot choose provider/model after acceptance'}
   Write-Output 'Accepted project retained editable provider and model, with no empty feedback'
  }
  (Get-Field Goal).SetValue('Read outman-smoke.txt from disk using Get-Content exactly once. No changes, no other actions, no subagents. Reply only with the file contents.')
  Press-Control Send
  $two=Wait-SmokeTurn 2
  Write-Output ($two|Select-Object status,error,written,change,read,resumed,calls,usage,isolated,defaultSpeed|ConvertTo-Json -Compress -Depth 6)
  if($two.status -ne 'needs_review' -or !$two.written -or !$two.read -or !$two.resumed -or !$two.defaultSpeed -or $two.calls -notcontains 'commandExecution'){throw 'Second turn did not confirm the file and resumed session'}
  # The database can finish before WinUI consumes the last event. Closing during
  # that gap would send an apparently running task to the tray.
  $null=Wait-Control Accept
  Write-Output 'Two authorized Codex turns verified disk, diff and resumed file read'
  if($server){
   Close-TestWindow
   $null = & node "$root/tests/fixtures/codex-smoke.mjs" $testId report loopback
   if($LASTEXITCODE){throw 'Cannot produce test report'}
   foreach($file in Get-ChildItem -LiteralPath $smokeProfile -File -Recurse -Force){
    if($file.LinkType){continue}
    $bytes=[IO.File]::ReadAllBytes($file.FullName)
    if([Text.Encoding]::UTF8.GetString($bytes).Contains($sample.marker) -or [Text.Encoding]::Unicode.GetString($bytes).Contains($sample.marker)){throw 'Test credential was persisted'}
   }
   Write-Output 'T08 synthetic marker absent from profile, worktrees, history, logs, database and report'
   $server.StandardInput.WriteLine('count')
   $before=$server.StandardOutput.ReadLine()
   Open-TestWindow -Local
   $null=Wait-Control Accept
   (Get-Field Goal).SetValue('Missing session credential')
   Press-Control Send
   $denied=Wait-SmokeTurn 3
   $server.StandardInput.WriteLine('count')
   if($denied.error -ne 'CREDENTIAL_DENIED' -or $denied.usage[2] -or $server.StandardOutput.ReadLine() -ne $before){throw 'Missing credentials did not stop the turn'}
   Write-Output 'T20 missing session credential denied before model use'
  }
 }finally{
  if($proc -and !$proc.HasExited){
   if(!$proc.CloseMainWindow() -or !$proc.WaitForExit(6000)){$proc.Kill();$null=$proc.WaitForExit(5000)}
  }
  if($server){
   $server.StandardInput.Close()
   if(!$server.WaitForExit(3000)){$server.Kill()}
  }
  if((Test-Path -LiteralPath $smokeProfile) -and (Resolve-Path -LiteralPath $smokeProfile).Path -eq $smokeProfile -and !(Get-Item $smokeProfile).LinkType){
   Remove-Item -LiteralPath $smokeProfile -Recurse -Force
  }
 }
}
