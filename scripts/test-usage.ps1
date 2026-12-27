function Test-UsageDashboard {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/usage.mjs" $testId
 if($LASTEXITCODE){throw 'Temporary usage history failed'}
 Open-TestWindow -Local
 Set-DemoSize 1380 800
 Press-Control Usage
 function Assert-UsageClosed {
   $null=Wait-Control UsageDetails
   if((Find-Control UsageRow0) -or (Find-Control UsageMore)){throw 'Usage detail appeared without user request'}
 }
 Assert-UsageClosed
 Wait-Evidence '仅 Outman'
 Wait-Evidence '未接入账单'
 Save-LayoutShot usage-local
 function Switch-Source([string]$option){
   Press-Control UsageSource
   if($option -eq 'IncludeLogs'){
     if((Wait-Control OutmanOnly).Current.Name -notmatch '仅 Outman · 已选择'){throw 'Wrong default source'}
     if($Screenshots){Save-LayoutShot usage-source}
   }elseif((Wait-Control IncludeLogs).Current.Name -notmatch 'Logs \+ Outman · Selected'){throw 'Wrong restored source'}
   Press-Control $option
 }
 $initial=[int](Wait-Control Total1).Current.Name
 Switch-Source IncludeLogs
 Wait-Evidence '3 条外部记录'
 if([int](Wait-Control Total1).Current.Name -ne $initial+3){throw 'Incorrect external count'}
 Wait-Evidence '3 条费用未知'
 Wait-Evidence 'Claude Sonnet'
 Assert-UsageClosed
 Save-LayoutShot usage-overview
 Press-Control ByProject
 Wait-Evidence '报表工具'
 Wait-Evidence '脚本库'
 Press-Control ByAgent
 Wait-Evidence '2 个智能体'
 Press-Control ByType
 Wait-Evidence '缓存写入'
 Save-LayoutShot usage-types
 Invoke-TestPicker ExportUsage '合并.csv'
 $data=@(Import-Csv -LiteralPath "$dir/合并.csv")
 $bill=@($data|Where-Object reconciledAt)
 if($bill.Count -ne 1 -or $bill[0].microUSD -ne '27000' -or $bill[0].source -ne 'paid' -or $bill[0].estimate -ne '30000' -or $bill[0].paidMinusEstimate -ne '-3000'){throw 'Reconciled CSV amount or estimate lost'}
 $logs=@($data|Where-Object origin -eq 'log')
 if($logs.Count -ne 3 -or ($logs|Measure-Object -Property tokens -Sum).Sum -ne 320 -or ($logs|Where-Object microUSD)){throw 'Merged CSV totals incorrect'}
 Assert-UsageClosed
 Press-Control UsageDates
 $null=Wait-Control UsageFrom
 $null=Wait-Control UsageTo
 Press-Control PrimaryButton
 Wait-Evidence '每小时用量'
 Press-Control Year
 Assert-UsageClosed
 $pattern=(Wait-Control UsageView).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 $pattern.SetScrollPercent(-1,100)
 Start-Sleep -Milliseconds 200
 Save-LayoutShot usage-activity
 Press-Control UsageDetails
 $null=Wait-Control UsageRow39
 Wait-Evidence '原估算  USD 0.030000.*差额  USD -0.003000'
 if(Find-Control UsageRow40){throw 'First page fetched more than 40 records'}
 $null=Wait-Control UsageMore
 Press-Control UsageMore
 $null=Wait-Control UsageRow41
 $null=Wait-Control UsageRow79
 if(Find-Control UsageRow80){throw 'Second page fetched more than 40 additional records'}
 Press-Control UsageDetails
 Assert-UsageClosed
 Press-Control UsageDetails
 $null=Wait-Control UsageRow0
 Press-Control GoBack
 Press-Control Usage
 Assert-UsageClosed
 $pattern=(Wait-Control UsageView).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 $pattern.SetScrollPercent(-1,0)
 Press-Control Theme
 Press-Control Month
 Save-LayoutShot usage-dark
 Press-Control Language
 Set-DemoSize 480 720
 foreach($key in 'Day','AnyTime','UsageDates','UsageSource','UsageFilters','ExportUsage','Scope','RefreshUsage','UsageUpdated'){Assert-WithinWindow $key}
 Save-LayoutShot usage-narrow
 Set-DemoSize 1380 800
 Close-TestWindow
 Open-TestWindow 'Ready' -Local
 Press-Control Usage
 Wait-Evidence '3 log records'
 Assert-UsageClosed
 function Add-TestCount([int]$n){
   $p=Join-Path $dir 'codex-home/sessions/2026/12/25/rollout-example.jsonl'
   $entry=@{timestamp=[DateTime]::UtcNow.ToString('o');type='event_msg';payload=@{type='token_count';info=@{total_token_usage=@{input_tokens=$n;cached_input_tokens=$n/2;output_tokens=$n/10}}}}
   Add-Content -LiteralPath $p -Encoding utf8NoBOM -Value ($entry|ConvertTo-Json -Compress -Depth 6)
 }
 function Wait-UsageCount([int]$n,[int]$seconds){
   $end=[DateTime]::UtcNow.AddSeconds($seconds)
   do{
    if((Wait-Control Total1).Current.Name -eq [string]$n){return}
    Start-Sleep -Milliseconds 500
   }while([DateTime]::UtcNow -lt $end)
   throw "Usage total did not update to $n"
 }
 $last=(Wait-Control UsageUpdated).Current.Name
 if($last -notmatch 'Updated \d\d:\d\d:\d\d'){throw "No success timestamp $last"}
 Start-Sleep -Milliseconds 1100
 Add-TestCount 300
 Press-Control RefreshUsage
 Wait-UsageCount ($initial+4) 15
 if((Wait-Control UsageUpdated).Current.Name -eq $last){throw 'Manual refresh did not change timestamp'}
 Assert-UsageClosed
 Write-Output 'Manual refresh detected appended record while details stayed collapsed'
 Add-TestCount 400
 Wait-UsageCount ($initial+5) 78
 Assert-UsageClosed
 Write-Output 'Automatic refresh detected appended record without interaction'
 Switch-Source OutmanOnly
 Assert-UsageClosed
 Press-Control UsageDetails
 $null=Wait-Control UsageRow0
 Wait-Evidence 'Outman only'
 if([int](Wait-Control Total1).Current.Name -ne $initial){throw 'Local totals not restored'}
 Write-Output 'Local/combined, persisted choice, dedup, all breakdowns, custom dates, more rows, export, themes and narrow layout passed'
}
