# Demo tasks use local processes and temporary Git worktrees only.
function Assert-InboxValue([string]$key,[string]$pattern){
  for($i=0;$i -lt 60;$i++){
   $item=Find-Control $key
   if($item -and $item.Current.Name -match $pattern){return}
   Start-Sleep -Milliseconds 120
  }
  throw "Unexpected $key [$($item.Current.Name)], expected $pattern"
 }

function Test-CrossInbox {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/inbox.mjs" $testId
 if($LASTEXITCODE){throw 'Failed to create temporary inbox tasks'}
 Open-TestWindow -Local
 Set-DemoSize 1260 800
 Press-Control Inbox
 Assert-InboxValue InboxAll '等我处理\s+3'
 Assert-InboxValue InboxChecks '需复查\s+1'
 Assert-InboxValue InboxReview '待验收\s+1'
 Assert-InboxValue InboxInterrupted '异常与中断\s+1'
 Press-Control InboxChecks
 Assert-InboxValue OverviewTask0 '检查清单格式'
 Wait-Evidence 'Error: 清单缺少字段'
 Press-Control OverviewTask0
 Assert-InboxValue Title '检查清单格式'
 Assert-InboxValue Location '清单项目'
 $log=(Wait-Control CheckLog1_1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($log.Current.ExpandCollapseState -ne 'Expanded'){throw 'Wrong check log state'}
 Wait-Evidence 'exit 7'
 Press-Control GoBack
 Press-Control InboxInterrupted
 Assert-InboxValue OverviewTask0 '准备日期表'
 Wait-Evidence '工作目录准备\s+·\s+执行失败'
 Press-Control OverviewTask0
 Assert-InboxValue Location '日历项目'
 Assert-InboxValue Title '准备日期表'
 $log=(Wait-Control PreparationLog).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($log.Current.ExpandCollapseState -ne 'Expanded'){throw 'Preparation failure was not opened'}
 Wait-Evidence 'Error: 日期表不存在'
 Press-Control GoBack
 Press-Control InboxReview
 Assert-InboxValue OverviewTask0 '核验日期显示'
 Press-Control OverviewTask0
 Assert-InboxValue Location '日历项目'
 Assert-InboxValue Title '核验日期显示'
 Press-Control Accept
 Press-Control PrimaryButton
 Wait-Evidence '人工已通过'
 if(Find-Control '未填写意见' -ByName){throw 'Empty review placeholder visible'}
 Press-Control Inbox
 Assert-InboxValue InboxAll '等我处理\s+2'
 Assert-InboxValue InboxReview '待验收\s+0'
 Assert-InboxValue InboxChecks '需复查\s+1'
 Assert-InboxValue InboxInterrupted '异常与中断\s+1'
 Write-Output 'Two local projects, failed check, failed preparation and manual review passed'
}

function Test-Inbox {
 . "$PSScriptRoot/test-layout.ps1"
 Open-TestWindow
 Set-DemoSize 1260 800
 Press-Control Inbox
 Wait-Evidence '已处理完所有待办'
 Assert-InboxValue InboxCost '暂无用量'
 Press-Control GoBack
 Press-Control Start
 $null=Wait-Control Repair
 Press-Control New
 $picker=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 (Get-Field Goal).SetValue('更新双语欢迎文案')
 Press-Control Start
 $null=Wait-Control Allow
 Press-Control Inbox
 Assert-InboxValue InboxKey '^2$'
 Assert-InboxValue InboxAll '等我处理\s+2'
 Assert-InboxValue InboxApproval '待审批\s+1'
 Assert-InboxValue InboxBudget '预算提醒\s+1'
 Assert-InboxValue InboxChecks '需复查\s+1'
 Assert-InboxValue InboxCost '0\.800000'
 Assert-InboxValue OverviewTask0 '更新双语欢迎文案'
 Assert-InboxValue OverviewTask1 '实现计费逻辑'
 if(Find-Control OverviewTask2){throw 'Double-counted task'}
 Wait-Evidence '写入 messages.md'
 Wait-Evidence 'node --test.*exit 1'
 Wait-Evidence '6 !== 16'
 Save-LayoutShot inbox
 Press-Control InboxApproval
 if(Find-Control OverviewTask1){throw 'Approval filter includes failure'}
 Press-Control OverviewTask0
 $null=Wait-Control Deny
 Wait-Evidence '写入 messages.md'
 Press-Control Deny
 $null=Wait-Control Accept
 Press-Control Inbox
 Assert-InboxValue InboxApproval '待审批\s+0'
 Assert-InboxValue InboxReview '待验收\s+1'
 Press-Control InboxChecks
 Assert-InboxValue OverviewTask0 '实现计费逻辑'
 Press-Control InboxRepair0
 $exp=(Wait-Control CheckLog1_1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($exp.Current.ExpandCollapseState -ne 'Expanded'){throw 'Inbox did not reveal the failure log'}
 $null=Wait-Control Repair
 Press-Control GoBack
 Assert-InboxValue OverviewTask0 '实现计费逻辑'
 if(Find-Control OverviewTask1){throw 'Lost category on return'}
 Press-Control InboxBudget
 Press-Control InboxLimittask0
 Wait-Evidence 'USD 0\.800000'
 (Get-Field Cap).SetValue('2000000')
 Press-Control Budget
 Wait-Evidence '预算设置已保存'
 Press-Control Done
 Assert-InboxValue InboxBudget '预算提醒\s+0'
 Wait-Evidence '当前分类没有任务'
 Press-Control InboxAll
 Press-Control Board
 $null=Wait-Control LanePending
 Assert-InboxValue OverviewTask0 '实现计费逻辑'
 Press-Control Rows
 Press-Control OverviewTask0
 $null=Wait-Control Repair
 if((Find-Control Notice).Current.Name -match '80%'){throw 'Stale budget warning after changing cap'}
 Press-Control Repair
 $null=Wait-Control Accept
 Press-Control Inbox
 Assert-InboxValue InboxChecks '需复查\s+0'
 Assert-InboxValue InboxReview '待验收\s+2'
 Press-Control InboxReview
 Press-Control OverviewTask0
 Press-Control Accept
 Press-Control PrimaryButton
 Wait-Evidence '人工已通过'
 if(Find-Control '未填写意见' -ByName){throw 'Empty review placeholder visible'}
 Press-Control Inbox
 Assert-InboxValue InboxKey '^1$'
 Assert-InboxValue InboxAll '等我处理\s+1'
 Assert-InboxValue OverviewTask0 '更新双语欢迎文案'
 Press-Control Theme
 Set-DemoSize 480 720
 foreach($key in 'InboxAll','InboxRunning','InboxReview','InboxCost','InboxApproval','InboxBudget','InboxChecks','InboxInterrupted','Board'){
   Assert-WithinWindow $key
 }
 Save-LayoutShot inbox-narrow
 Set-DemoSize 1260 800
 Press-Control Language
 Assert-InboxValue InboxReview 'Ready for review\s+1'
 Press-Control InboxCost
 Wait-Evidence 'Hourly usage'
 Write-Output 'Inbox deduplication, approvals, repair log, budget, review, counts, board, narrow layout and today usage passed'
}
