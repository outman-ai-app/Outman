function Select-DemoFilter([string]$key,[string]$pattern){
 $combo=Wait-Control "Filter_$key"
 $picker=$combo.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 $list=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
 for($i=0;$i -lt 30;$i++){
  $items=$combo.FindAll([Windows.Automation.TreeScope]::Descendants,$list)
  $match=$items | Where-Object {$_.Current.Name -match $pattern} | Select-Object -First 1
  if($match){break}
  Start-Sleep -Milliseconds 100
 }
 if(!$match){throw "No option $pattern in $key, choices: $($items.Current.Name)"}
 $match.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 Start-Sleep -Milliseconds 180
}
function Test-WorkspaceFilters {
 function Wait-FiltersClosed {
  for($i=0;$i -lt 60;$i++){
   if(!(Find-Control Filter_projectId) -and !(Find-Control PrimaryButton)){return}
   Start-Sleep -Milliseconds 100
  }
  throw 'Filter dialog did not close'
 }
 Open-TestWindow
 Press-Control Start
 Wait-Evidence 'exit 1'
 Press-Control Repair
 Wait-Evidence 'exit 0'
 Press-Control Overview
 Press-Control TaskFilters
 Select-DemoFilter agent '^fixture$'
 Select-DemoFilter projectId ' · '
 Press-Control PrimaryButton
 Wait-FiltersClosed
 Wait-Evidence '筛选任务  ·  2'
 $null=Wait-Control OverviewTask0
 Press-Control Board
 $null=Wait-Control OverviewTask0
 Press-Control Rows
 Press-Control TaskFilters
 Press-Control SecondaryButton
 Wait-FiltersClosed
 $null=Wait-Control '筛选任务' -ByName
 if((Wait-Control TaskFilters).Current.Name -ne '筛选任务'){throw 'Task filters not cleared'}
 Wait-Evidence '实现计费逻辑'
 Press-Control Usage
 Wait-Evidence '0\.850000'
 Press-Control UsageFilters
 Select-DemoFilter projectId ' · '
 Select-DemoFilter taskId '实现计费逻辑'
 Select-DemoFilter agent '^fixture$'
 Select-DemoFilter provider '^默认$'
 Select-DemoFilter model '^默认$'
 Select-DemoFilter repair '^返工$'
 Press-Control PrimaryButton
 Wait-FiltersClosed
 Wait-Evidence '筛选用量  ·  6'
 Wait-Evidence '0\.050000'
 if(Find-Control UsageRow0){throw 'Filtering opened usage records'}
 Press-Control UsageDetails
 $null=Wait-Control UsageRow0
 if((Wait-Control Total2).Current.Name -ne '0.050000' -or (Find-Control UsageRow1)){throw 'Repair filter totals or rows incorrect'}
 Invoke-TestPicker ExportUsage '返工 明细.csv'
 $records=@(Import-Csv -LiteralPath "$dir/返工 明细.csv")
 if($records.Count -ne 1 -or $records[0].repair -ne 'true' -or $records[0].microUSD -ne '50000' -or
    $records[0].provider -ne 'default' -or !$records[0].taskId -or !$records[0].projectId){throw 'CSV did not respect filters'}
 Press-Control UsageFilters
 Press-Control SecondaryButton
 Wait-FiltersClosed
 Wait-Evidence '0\.850000'
 $null=Wait-Control UsageRow1
 Write-Output 'T07 T09 task, board and usage filters, repair totals, CSV and clear'
}
