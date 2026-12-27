function Test-ScheduledDispatch {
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
 Invoke-TestPicker Choose 'scheduled project'
 if((Wait-Control TrustPath).Current.Name -cne $repo){throw 'Unexpected schedule-test trust path'}
 Press-Control PrimaryButton
 Wait-Evidence 'scheduled project'
 Press-Control Schedule
 Press-Control AddPlan
 $null=Wait-Control PlanDate
 $projectControl=Wait-Control PlanProject
 $projectDropdown=$projectControl.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $projectSelection=$projectControl.GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()
 if($projectSelection.Count -ne 1){throw "Expected one selected disposable project, found $($projectSelection.Count)"}
 for($attempt=0;$attempt -lt 12;$attempt++){
  if($proc.HasExited){throw "Window exited during repeated project dropdown test: $($proc.ExitCode)"}
  try{$projectDropdown.Expand()}catch{throw "Project dropdown expand failed on attempt $attempt, IsEnabled=$($projectDropdown.Current.IsEnabled), state=$($projectDropdown.Current.ExpandCollapseState): $($_.Exception.Message)"}
  if($projectDropdown.Current.ExpandCollapseState -ne [Windows.Automation.ExpandCollapseState]::Expanded){throw "Project dropdown did not open on attempt $attempt"}
  $projectSelection[0].GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($projectDropdown.Current.ExpandCollapseState -eq [Windows.Automation.ExpandCollapseState]::Expanded){$projectDropdown.Collapse()}
  if($projectDropdown.Current.ExpandCollapseState -ne [Windows.Automation.ExpandCollapseState]::Collapsed){throw "Project dropdown did not close on attempt $attempt"}
 }
 Write-Output 'Project dropdown opened and selected the same project 12 times without blocking the window.'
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
 $trigger=(Get-Date).AddMinutes(2).ToString('HH:mm')
 $plan=@{title='Smoke schedule';goal='仅创建隔离测试任务，不执行真实模型';time=$trigger;repeat=0;enabled=$true;projectId=$project.id;agent='codex';provider='';model='';providerVersion=0;lastRunDay='';permissionMode='workspace-write';timeoutSeconds=900}
 $list=@{version=1;items=@($plan)}|ConvertTo-Json -Depth 8
 [IO.File]::WriteAllText((Join-Path $dir 'drafts.json'),$list,[Text.UTF8Encoding]::new($false))

 Open-TestWindow -Local
 Press-Control Schedule
 $null=Wait-Control EditPlan0
 Press-Control EditPlan0
 $toggle=(Wait-Control PlanEnabled).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 if($toggle.Current.ToggleState -ne [Windows.Automation.ToggleState]::On){throw 'Enabled schedule did not survive application restart'}
 if((Get-Field PlanTime).Current.Value -ne $trigger){throw 'Scheduled local time did not survive restart'}
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 $saved=(Get-Content "$dir/drafts.json" -Raw | ConvertFrom-Json).items[0]
 if($saved.scheduleType -ne 2 -or $saved.permissionMode -ne 'workspace-write' -or $saved.timeoutSeconds -ne 900){throw 'Legacy migration failed'}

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
 Start-Sleep -Seconds 20
 $query="const{DatabaseSync}=require('node:sqlite');const d=new DatabaseSync(process.argv[1],{readOnly:true});const a=d.prepare('select doc from tasks').all().map(x=>JSON.parse(x.doc));console.log(JSON.stringify(a.map(x=>({agent:x.agent,provider:x.provider,model:x.model,limits:x.limits,policy:x.runs[0]?.schedule,runs:(x.runs||[]).map(r=>r.options)}))))"
 $rows=(& node -e $query $dbPath|Out-String|ConvertFrom-Json)
 if(@($rows).Count -ne 1 -or $rows[0].agent -ne 'codex' -or !$rows[0].runs -or
    $rows[0].runs[0].permissionMode -ne 'workspace-write' -or $rows[0].limits.seconds -ne 900 -or $rows[0].policy.scope -ne 1 -or $rows[0].policy.id -ne $saved.id){
  throw "Scheduled task record or scheduled options were not persisted: $($rows|ConvertTo-Json -Compress -Depth 6)"
 }
 Write-Output 'Windows timer created one isolated scheduled Codex task with workspace-write options and a 15-minute limit. The test PATH contains no Codex CLI, so no model was called.'
 Close-TestWindow
}
