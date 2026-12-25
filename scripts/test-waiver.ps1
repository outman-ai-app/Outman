# Only exercise disposable Git worktrees. Never start an Agent.
function Test-ReviewEvidence([switch]$Slow){
 . "$PSScriptRoot/test-layout.ps1"
 if($Slow){node "$root/tests/fixtures/review.mjs" $testId slow}
 else{node "$root/tests/fixtures/review.mjs" $testId}
 if($LASTEXITCODE){throw 'Review fixture failed'}
 Open-TestWindow -Local
 Set-DemoSize 1260 800
 $null=Wait-Control CurrentAgent
 Press-Control Checks
 if($Slow){
  Press-Control Retry
  $null=Wait-Control Stop
  for($i=0;$i -lt 100;$i++){
   $found=Get-ChildItem -LiteralPath "$dir/worktrees" -Recurse -File -Filter check-start
   if($found){break}
   Start-Sleep -Milliseconds 100
  }
  if(!$found){throw 'Slow command did not start'}
  Press-Control Stop
  Wait-Evidence '检查已取消'
  Wait-Evidence '未执行 · 已取消'
  Wait-Evidence 'exit 0'
  if((Find-Control Accept) -or (Find-Control Waive)){throw 'Cancelled evidence can be accepted'}
  if(Get-ChildItem -LiteralPath "$dir/worktrees" -Recurse -File -Filter not-run.txt){throw 'Later command executed'}
  Write-Output 'Standalone checks stopped without Agent, completed check kept, tail skipped'
  return
 }
 Wait-Evidence 'exit 7'
 if(Find-Control Accept){throw 'Failed checks allowed normal acceptance'}
 Press-Control Waive
 $null=Wait-Control Criterion1
 function Set-ReviewChoice([string]$key){
   (Wait-Control $key).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
   Start-Sleep -Milliseconds 120
 }
 Set-ReviewChoice Criterion0
 Set-ReviewChoice WaiveCriterion1
 if((Find-Control Criterion1).Current.IsEnabled -or (Find-Control WaiveCriterion0).Current.IsEnabled){throw 'Conflicting choices enabled'}
 (Get-Field WaiverReason).SetValue('海外时区待实测')
 if((Find-Control PrimaryButton).Current.IsEnabled){throw 'Missing failed check allowed'}
 Set-ReviewChoice WaiveCheck0
 (Get-Field WaiverReason).SetValue('    ')
 Start-Sleep -Milliseconds 150
 if((Find-Control PrimaryButton).Current.IsEnabled){throw 'Whitespace-only waiver allowed'}
 (Get-Field WaiverReason).SetValue('海外时区待实测，本次仅验收中文日期')
 $null=Wait-Control PrimaryButton
 Wait-Evidence '豁免并通过'
 Save-LayoutShot waiver
 Press-Control PrimaryButton
 Wait-Evidence '人工已通过'
 Wait-Evidence '已核验 · 中文日期正确'
 Wait-Evidence '已豁免（未验证） · 海外时区核验'
 Wait-Evidence '人工豁免 · 海外时区待实测'
 Wait-Evidence 'exit 7.*人工豁免'
 Close-TestWindow
 Open-TestWindow -Local
 Press-Control Checks
 Wait-Evidence '已豁免（未验证） · 海外时区核验'
 Invoke-TestPicker Export '人工豁免.md'
 $report=Get-Content -LiteralPath "$dir/人工豁免.md" -Raw
 if($report -notmatch 'failed · exit 7 .*人工豁免' -or $report -notmatch '人工豁免 · 海外时区待实测' -or $report -match 'console.error'){throw 'Exported waiver mismatch'}
 Press-Control Retry
 $null=Wait-Control Waive
 Press-Control Waive
 $null=Wait-Control Criterion0
 if((Find-Control PrimaryButton).Current.IsEnabled -or (Find-Control WaiverReason)){throw 'New review inherited waivers'}
 Press-Control CloseButton
 Write-Output 'Original failed status, mutual exclusions, reason validation, restart, Markdown and fresh review passed'
}
