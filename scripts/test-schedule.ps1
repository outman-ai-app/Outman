function Assert-PlanProjectClosed([string]$name){
 for($i=0;$i -lt 30;$i++){
  $picker=(Wait-Control PlanProject).Current
  if($picker.ItemStatus -eq '已收起' -and $picker.Name -ceq "项目 · $name" -and !(Find-Control PlanProjectOption0)){return}
  Start-Sleep -Milliseconds 50
 }
 throw "Expected closed project picker for $name, found $($picker.Name) $($picker.ItemStatus)"
}
function Test-PlanProjectSwitch([string]$workspace,[string]$target){
 function Get-PlanProjectOption([string]$name){
  foreach($id in 'PlanProjectOption0','PlanProjectOption1'){
   $option=Wait-Control $id
   if($option.Current.Name -ceq "$name · $(Join-Path $dir $name)"){return $option}
  }
  throw "Missing plan project option for $name"
 }
 Press-Control Schedule
 Press-Control AddPlan
 Assert-PlanProjectClosed $workspace
 (Get-Field PlanName).SetValue('项目隔离')
 (Get-Field PlanGoal).SetValue('项目切换测试')
 for($i=0;$i -lt 13;$i++){
  $next=if($i%2){$workspace}else{$target}
  Press-Control PlanProject
  $choice=Get-PlanProjectOption $next
  if($choice.Current.ItemStatus -eq '已选中'){throw "Unexpected project row on switch $i"}
  $choice.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  Assert-PlanProjectClosed $next
 }
 Press-Control PlanProject
 $null=Wait-Control PlanProjectOption0
 Press-Control Market
 $null=Wait-Control MarketSearch
 Press-Control Schedule
 Assert-PlanProjectClosed $target
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 Close-TestWindow
 Open-TestWindow -Local
 Wait-Evidence "$workspace 的历史"
 if((Wait-Control Location).Current.Name -cne $workspace){throw 'Plan changed the active workspace'}
 Press-Control Schedule
 Press-Control EditPlan0
 Assert-PlanProjectClosed $target
 Press-Control PlanProject
 $choice=Get-PlanProjectOption $target
 if($choice.Current.ItemStatus -ne '已选中'){throw 'Restored plan lost the project selection'}
 $choice.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
 Assert-PlanProjectClosed $target
 if((Wait-Control EditorTitle).Current.Name -ne '已保存'){throw 'Reselecting the saved project marked the plan dirty'}
 Press-Control PlanProject
 (Get-PlanProjectOption $workspace).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
 Assert-PlanProjectClosed $workspace
 if((Wait-Control EditorTitle).Current.Name -ne '尚未保存'){throw 'Changing the project did not mark the plan dirty'}
 Press-Control CancelPlan
 Press-Control EditPlan0
 Assert-PlanProjectClosed $target
 Press-Control CancelPlan
 Press-Control New
 Wait-Evidence "$workspace 的历史"
 Write-Output 'Plan switched projects 13 times. Restart, workspace isolation, dirty state and cancel passed.'
}
function Test-ScheduleNotice {
 $null=New-Item -ItemType Directory -Path $dir
 $plan=@{title='启动失败定位';goal='不得运行';time='09:00';repeat=0;enabled=$true;
  scheduleType=1;intervalMinutes=1;anchor=[DateTimeOffset]::Now.ToUnixTimeSeconds()-180;
  projectId='missing-project';agent='codex';provider='';model='';providerVersion=0}
 @{version=1;items=@($plan)}|ConvertTo-Json -Depth 6|Set-Content -LiteralPath "$dir/drafts.json" -Encoding utf8NoBOM
 '{"version":1,"closeAction":"exit","confirmExit":false}'|Set-Content -LiteralPath "$dir/window.json" -Encoding utf8NoBOM
 Open-TestWindow -Local
 $null=Wait-Control NotificationOpen
 if((Wait-Control BannerBody).Current.Name -notmatch '启动失败定位.*请检查项目'){throw 'Missing actionable schedule error'}
 if((Wait-Control NotificationOpen).Current.Name -ne '查看计划'){throw 'Expected failed schedule target'}
 Press-Control NotificationOpen
 if((Get-Field PlanName).Current.Value -ne $plan.title){throw 'Notification opened another schedule'}
 Wait-Evidence '请检查项目和参考目录是否可用'
 $saved=(Get-Content "$dir/drafts.json" -Raw|ConvertFrom-Json).items[0]
 if($saved.dispatch -ne 'PROJECT_NOT_FOUND' -or $saved.submittedTask){throw 'Missing project should not launch a task'}
 Close-TestWindow
 Write-Output 'Startup failure notification opened the correct plan. Explicit exit without confirmation passed.'
}
function Test-ScheduledDispatch {
 . "$PSScriptRoot/test-tray.ps1"
 function Hide-ScheduledWindow {
  [DemoTray]::Post($handle,$proc.Id,16,0,0)
  Wait-TrayState { ![DemoTray]::IsWindowVisible($handle) } 'scheduled window in notification area'
 }
 function Exit-ScheduledWindow([switch]$Cancel){
  $menu=Get-OutmanTrayMenu
  $labels=[DemoTray]::MenuText($menu)
  if($labels -notmatch '已启用计划 · 3' -or $labels -notmatch '下次运行 · \d{4}-\d\d-\d\d \d\d:\d\d'){throw "Unexpected schedule menu: $labels"}
  [DemoTray]::SelectCommand($menu,$proc.Id,2)
  Wait-TrayState { [DemoTray]::Question($handle,$proc.Id) -ne 0 } 'schedule exit confirmation'
  $dialog=[DemoTray]::Question($handle,$proc.Id)
  $question=[Windows.Automation.AutomationElement]::FromHandle($dialog)
  $names=$question.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) | ForEach-Object {$_.Current.Name}
  if(($names -join ' ') -notmatch '退出后定时任务会停止'){throw 'Missing schedule exit warning'}
  [DemoTray]::Answer($dialog,$proc.Id,!$Cancel)
  if($Cancel){
   Wait-TrayState { ![DemoTray]::IsWindowVisible($dialog) } 'dismissed schedule exit'
   return
  }
  if(!$proc.WaitForExit(16000) -or $proc.ExitCode -ne 0){throw 'Scheduled client failed to quit'}
 }
 $repo=Join-Path $dir 'scheduled project'
 New-Item -ItemType Directory -Path $repo -Force|Out-Null
 $git=(Get-Command git -ErrorAction Stop).Source
 & $git init -q -b main $repo
 if($LASTEXITCODE){throw 'Could not initialize the disposable scheduled-task repository'}
 & $git -C $repo -c user.name=Test -c user.email=test@example.invalid -c commit.gpgsign=false commit -qm initial --allow-empty
 if($LASTEXITCODE){throw 'Could not create the disposable repository baseline'}

 Open-TestWindow -Local
 . "$PSScriptRoot/test-layout.ps1"
 Set-DemoSize 1160 800
 Press-Control Schedule
 Press-Control AddPlan
 $null=Wait-Control PlanName
 $emptyPicker=Find-Control PlanProject
 if(!$emptyPicker -or $emptyPicker.Current.IsEnabled -or $emptyPicker.Current.Name -cne '项目 · 暂无项目'){throw 'Expected a disabled project picker for an empty workspace'}
 Press-Control CancelPlan
 Press-Control New
 Invoke-TestPicker Choose 'scheduled project'
 if((Wait-Control TrustPath).Current.Name -cne $repo){throw 'Unexpected schedule-test trust path'}
 Press-Control PrimaryButton
 Wait-Evidence 'scheduled project'
 Press-Control Schedule
 Press-Control AddPlan
 $null=Wait-Control PlanDate
 Assert-PlanProjectClosed 'scheduled project'
 for($attempt=0;$attempt -lt 12;$attempt++){
  Press-Control PlanProject
  $row=(Wait-Control PlanProjectOption0).Current
  if((Wait-Control PlanProject).Current.ItemStatus -ne '已展开' -or $row.Name -cne "scheduled project · $repo" -or $row.ItemStatus -ne '已选中' -or (Find-Control PlanProjectOption1)){throw "Incorrect project selection on attempt $attempt"}
  Press-Control PlanProjectOption0
  Assert-PlanProjectClosed 'scheduled project'
 }
 Press-Control PlanProject
 $null=Wait-Control PlanProjectOption0
 Press-Control PlanProject
 Assert-PlanProjectClosed 'scheduled project'
 Set-DemoSize 480 740
 (Wait-Control PlanProject).SetFocus()
 Press-Key 13
 (Wait-Control PlanProjectOption0).SetFocus()
 Assert-WithinWindow PlanProjectOption0
 Save-LayoutShot schedule-picker
 Press-Key 27
 Assert-PlanProjectClosed 'scheduled project'
 Assert-DemoFocus PlanProject
 Set-DemoSize 1160 800
 (Get-ScrollView ScheduleView).SetScrollPercent(-1,0)
 Write-Output 'Inline picker passed 12 selections, toggle, narrow layout, Enter, Escape and focus restoration.'
 Wait-Evidence 尚未保存
 Save-LayoutShot schedule-editor
 $scroll=(Wait-Control ScheduleView).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 $scroll.SetScrollPercent(-1,85)
 Save-LayoutShot schedule-permissions
 $scroll.SetScrollPercent(-1,100)
 Save-LayoutShot schedule-limits
 $scroll.SetScrollPercent(-1,0)
 (Get-Field PlanName).SetValue('工作日检查')
 (Get-Field PlanGoal).SetValue('## 检查改动')
 Press-Control Freq1
 (Get-Field PlanInterval).SetValue('1a')
 Press-Control SavePlan
 Wait-Evidence '整数分钟数'
 Press-Control Freq4
 (Get-Field PlanCron).SetValue('0,61 9 * * 1-5')
 Press-Control SavePlan
 Wait-Evidence '五段 Cron'
 (Get-Field PlanCron).SetValue('*/15 9-17 * * 1-5')
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 Press-Control EditPlan0
 Wait-Evidence 已保存
 if((Get-Field PlanCron).Current.Value -ne '*/15 9-17 * * 1-5'){throw 'Cron not restored'}
 Press-Control Freq3
 Wait-Evidence 尚未保存
 Press-Control PlanWeek5
 Press-Control PlanWeek6
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 $saved=(Get-Content "$dir/drafts.json" -Raw | ConvertFrom-Json).items[0]
 if ($saved.scheduleType -ne 3 -or $saved.weekMask -ne 31 -or $saved.timeoutSeconds -ne 3600 -or $saved.keep -ne 100 -or $saved.enabled) {throw "New plan defaults or weekday mask invalid $($saved|ConvertTo-Json -Compress)"}
 Close-TestWindow

 $dbPath=Join-Path $dir 'workspace.sqlite'
 $projectQuery="const{DatabaseSync}=require('node:sqlite');const d=new DatabaseSync(process.argv[1],{readOnly:true});const r=d.prepare('select doc from projects limit 1').get();if(!r)process.exit(2);console.log(r.doc)"
 $project=(& node -e $projectQuery $dbPath|Out-String|ConvertFrom-Json)
 if(!$project.id){throw 'Trusted test project was not persisted'}
 if($saved.projectId -cne $project.id){throw 'Saved plan targeted the wrong project'}
 $saved.projectId='unavailable-test-project'
 $saved.agent='codex'
 @{version=1;items=@($saved)}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath "$dir/drafts.json" -Encoding utf8NoBOM
 Open-TestWindow -Local
 Press-Control Schedule
 Press-Control EditPlan0
 Assert-PlanProjectClosed '不可用项目 · unavailable-test-project'
 (Wait-Control PlanEnabled).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
 Press-Control SavePlan
 Wait-Evidence '项目不可用，请重新选择项目'
 $blocked=(Get-Content "$dir/drafts.json" -Raw|ConvertFrom-Json).items[0]
 if($blocked.enabled -or $blocked.projectId -cne $saved.projectId){throw 'Unavailable project was enabled or silently replaced'}
 Press-Control PlanProject
 Press-Control PlanProjectOption0
 Assert-PlanProjectClosed 'scheduled project'
 Press-Control CancelPlan
 Close-TestWindow
 Write-Output 'Empty workspace and unavailable plan target handled without an implicit project switch.'
 $triggerAt=(Get-Date).AddMinutes(2)
 $trigger=$triggerAt.ToString('HH:mm')
 $plan=@{title='Smoke schedule';goal='仅创建隔离测试任务，不执行真实模型';time=$trigger;repeat=0;enabled=$true;projectId=$project.id;agent='codex';provider='';model='';providerVersion=0;lastRunDay='';permissionMode='workspace-write';timeoutSeconds=900}
 $missing=$plan.Clone()
 $missing.title='已移除项目'
 $missing.projectId='missing-project'
 $stale=$plan.Clone()
 $stale.title='失效渠道'
 $stale.provider='missing-channel'
 $stale.providerVersion=1
 $stale.model='test-only'
 $missed=$plan.Clone()
 $missed.title='错过的一次性计划'
 $missed.scheduleType=0
 $missed.date=(Get-Date).AddDays(-1).ToString('yyyy-MM-dd')
 $list=@{version=1;items=@($plan,$missing,$stale,$missed)}|ConvertTo-Json -Depth 8
 [IO.File]::WriteAllText((Join-Path $dir 'drafts.json'),$list,[Text.UTF8Encoding]::new($false))

 Open-TestWindow -Local
 $handle=$proc.MainWindowHandle
 Press-Control Schedule
 $null=Wait-Control EditPlan0
 Wait-Evidence ('下次运行 · '+$triggerAt.ToString('yyyy-MM-dd HH:mm'))
 Press-Control EditPlan0
 $toggle=(Wait-Control PlanEnabled).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 if($toggle.Current.ToggleState -ne [Windows.Automation.ToggleState]::On){throw 'Enabled schedule did not survive application restart'}
 if((Get-Field PlanTime).Current.Value -ne $trigger){throw 'Scheduled local time did not survive restart'}
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 $saved=(Get-Content "$dir/drafts.json" -Raw | ConvertFrom-Json).items[0]
 if($saved.scheduleType -ne 2 -or $saved.permissionMode -ne 'workspace-write' -or $saved.timeoutSeconds -ne 900){throw 'Legacy migration failed'}
 Press-Control EditPlan0
 Hide-ScheduledWindow
 Exit-ScheduledWindow -Cancel
 if([DemoTray]::IsWindowVisible($handle)){throw 'Cancel unexpectedly restored window'}
 Write-Output "Waiting for scheduled dispatch at $trigger while hidden. Exit cancelled."

 $deadline=[DateTime]::Now.AddMinutes(3)
 $countQuery="const{DatabaseSync}=require('node:sqlite');const d=new DatabaseSync(process.argv[1],{readOnly:true});console.log(d.prepare('select count(*) n from tasks').get().n)"
 $matched=$false
 while([DateTime]::Now -lt $deadline){
  $count=(& node -e $countQuery $dbPath|Out-String).Trim()
  if($count -eq '1'){$matched=$true;break}
  if($count -match '^\d+$' -and [int]$count -gt 1){throw "Scheduler created duplicate tasks: $count"}
  if($proc.HasExited){throw "Outman exited during scheduled dispatch: $($proc.ExitCode)"}
  Start-Sleep -Seconds 1
 }
 if(!$matched){
  $savedPlan=Get-Content -LiteralPath (Join-Path $dir 'drafts.json') -Raw|ConvertFrom-Json
  $diagnosticQuery="const{DatabaseSync}=require('node:sqlite');const d=new DatabaseSync(process.argv[1],{readOnly:true});console.log(JSON.stringify(d.prepare('select doc from tasks').all().map(x=>JSON.parse(x.doc))))"
  $tasks=(& node -e $diagnosticQuery $dbPath|Out-String)
  throw "Scheduler did not submit the due task. time=$trigger, lastRunDay=$($savedPlan.items[0].lastRunDay), now=$([DateTime]::Now.ToString('yyyy-MM-dd HH:mm:ss')), tasks=$tasks"
 }

 # Keep the app open across another timer tick to verify the day stamp prevents duplicates.
 if([DemoTray]::IsWindowVisible($handle)){throw 'Scheduled dispatch unexpectedly showed the window'}
 foreach($event in 18,7,18){[DemoTray]::Post($handle,$proc.Id,0x218,$event,0)}
 Start-Sleep -Seconds 20
 $menu=Get-OutmanTrayMenu
 $expected='下次运行 · '+$triggerAt.AddDays(1).ToString('yyyy-MM-dd HH:mm')
 if(![DemoTray]::MenuText($menu).Contains($expected)){throw "Wrong next dispatch, expected $expected"}
 [DemoTray]::SelectCommand($menu,$proc.Id,3)
 Wait-TrayState { [DemoTray]::IsWindowVisible($handle) } 'open schedule from tray'
 Write-Output 'Hidden timer, repeated simulated resume notifications and next-day tray time checked.'
 $query="const{DatabaseSync}=require('node:sqlite');const d=new DatabaseSync(process.argv[1],{readOnly:true});const a=d.prepare('select doc from tasks').all().map(x=>JSON.parse(x.doc));console.log(JSON.stringify(a.map(x=>({agent:x.agent,provider:x.provider,model:x.model,limits:x.limits,policy:x.runs[0]?.schedule,runs:(x.runs||[]).map(r=>r.options)}))))"
 $rows=(& node -e $query $dbPath|Out-String|ConvertFrom-Json)
 if(@($rows).Count -ne 1 -or $rows[0].agent -ne 'codex' -or !$rows[0].runs -or
    $rows[0].runs[0].permissionMode -ne 'workspace-write' -or $rows[0].limits.seconds -ne 900 -or $rows[0].policy.scope -ne 1 -or $rows[0].policy.id -ne $saved.id){
  throw "Scheduled task record or scheduled options were not persisted: $($rows|ConvertTo-Json -Compress -Depth 6)"
 }
 Write-Output 'Windows timer created one isolated scheduled Codex task with workspace-write options and a 15-minute limit. The test PATH contains no Codex CLI, so no model was called.'
 $result=(Wait-Control PlanResult).Current.Name
 if($result -notmatch '运行失败' -or $result -notmatch 'Agent'){throw "Missing scheduled failure reason: $result"}
 if((Wait-Control ScheduledRun1).Current.Name -notmatch '运行失败'){throw 'Live scheduled history did not refresh'}
 $items=(Get-Content "$dir/drafts.json" -Raw|ConvertFrom-Json).items
 if($items[0].dispatch -ne 'SUBMITTED' -or $items[1].dispatch -ne 'PROJECT_NOT_FOUND' -or $items[2].dispatch -ne 'CHANNEL_UNAVAILABLE' -or $items[3].dispatch -ne 'MISSED' -or $items[3].enabled){throw "Unexpected plan results: $($items.dispatch)"}
 Press-Control ScheduledRun1
 $null=Wait-Control CurrentAgent
 Hide-ScheduledWindow
 Exit-ScheduledWindow
 Open-TestWindow -Local
 $handle=$proc.MainWindowHandle
 Press-Control Schedule
 Wait-Evidence $expected
 Wait-Evidence '请检查项目和参考目录是否可用'
 Wait-Evidence '已错过，未补跑'
 Wait-Evidence '请核对项目并重新选择渠道'
 Press-Control EditPlan0
 $null=Wait-Control ScheduledRun1
 Press-Control PlanRunNow
 Press-Control PrimaryButton
 $null=Wait-Control ScheduledRun2
 for($i=0;$i -lt 80;$i++){
  $latest=(Wait-Control ScheduledRun1).Current.Name
  if($latest -match '运行失败' -and (Find-Control PlanRunNow).Current.IsEnabled){break}
  Start-Sleep -Milliseconds 150
 }
 if($i -eq 80){throw "Retried task never reached a terminal state: $latest"}
 $after=(Get-Content "$dir/drafts.json" -Raw|ConvertFrom-Json).items[0]
 if($after.lastMinute -ne $items[0].lastMinute -or $after.attempt -eq $items[0].attempt -or !$after.submittedTask -or $after.submittedTask -eq $items[0].submittedTask){throw 'Retry overwrote the timer stamp or failed to create an independent task'}
 Stop-TestService
 $null=Wait-Control Reconnect
 Press-Control Reconnect
 $null=Wait-Control '就绪' -ByName
 $null=Wait-Control ScheduledRun2
 Start-Sleep -Seconds 17
 if((& node -e $countQuery $dbPath|Out-String).Trim() -ne '2'){throw 'Reconnect changed the number of scheduled tasks'}
 Write-Output 'Service reconnect retained both attempts and did not replay a scheduled run.'
 Write-Output 'Simultaneous due plans, missing repository, invalid channel, missed one-off, live history, restart and retry passed.'
 Press-Control Options
 Select-Setting CloseAction '退出 Outman'
 [DemoTray]::Post($handle,$proc.Id,16,0,0)
 Wait-TrayState { [DemoTray]::Question($handle,$proc.Id) -ne 0 } 'explicit exit setting with schedules'
 [DemoTray]::Answer([DemoTray]::Question($handle,$proc.Id),$proc.Id,$true)
 if(!$proc.WaitForExit(16000) -or $proc.ExitCode -ne 0){throw 'Exit setting did not quit'}
 Write-Output 'Explicit exit preference with enabled schedules honored.'
}
