# Work only with a disposable, unstarted draft. No Agent run or provider connection.
function Test-ProjectChecks {
 node "$root/tests/fixtures/projects.mjs" $testId
 if($LASTEXITCODE){throw 'Failed to create isolated projects'}
 Open-TestWindow -Local
 Wait-Evidence '项目 [AB] 的历史'
 $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
 $row=(Wait-Control Tasks).FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
 $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 $null=Wait-Control CurrentAgent
 Press-Control Options
 Press-Control Pref0
 Press-Control Concurrency
 (Get-Field RunLimit).SetValue('0')
 Start-Sleep -Milliseconds 250
 if((Find-Control PrimaryButton).Current.IsEnabled){throw 'Invalid concurrency accepted'}
 (Get-Field RunLimit).SetValue('3')
 Press-Control PrimaryButton
 Wait-Evidence '并发任务数 · 3'
 Press-Control Pref3
 Press-Control RepairLimit
 (Get-Field RunLimit).SetValue('4')
 Press-Control PrimaryButton
 Wait-Evidence '自动返工 · 4 次上限'
 if((Find-Control DayCap).Current.IsEnabled -or (Find-Control MonthCap).Current.IsEnabled){throw 'Unpriced shared budget enabled'}
 (Get-Field Rates).SetValue('2000000,500000,1000000,8000000')
 (Get-Field DayCap).SetValue('0')
 Wait-Evidence '预算请填写正整数'
 if((Find-Control Budget).Current.IsEnabled){throw 'Zero shared budget accepted'}
 (Get-Field DayCap).SetValue('4000000')
 (Get-Field MonthCap).SetValue('17000000')
 Wait-Evidence '共享预算达到上限'
 Press-Control Budget
 Wait-Evidence '预算设置已保存'
 Wait-Evidence '项目每日\s+USD 4\.000000'
 Press-Control Pref1
 Press-Control EditChecks
 Press-Control AddCheck
 (Get-Field CheckProgram).SetValue('node')
 (Get-Field CheckArguments).SetValue("--version")
 (Get-Field CheckTimeout).SetValue('15')
 (Get-Field ManualCriteria).SetValue("中文路径可用`r确认按钮可用")
 Press-Control PrimaryButton
 Wait-Evidence '已保存项目默认值'
 Wait-Evidence '1 条自定义检查 · 2 条人工验收条件'
 Press-Control Done
 Close-TestWindow
 Open-TestWindow -Local
 $null=Wait-Control CurrentAgent
 Press-Control Options
 Press-Control Pref0
 Wait-Evidence '并发任务数 · 3'
 Press-Control Pref3
 Wait-Evidence '自动返工 · 4 次上限'
 Wait-Evidence '项目每日\s+USD 4\.000000'
 Wait-Evidence '账户每月\s+USD 17\.000000'
 Press-Control RepairLimit
 (Get-Field RunLimit).SetValue('0')
 Press-Control PrimaryButton
 Wait-Evidence '自动返工 · 已关闭'
 Write-Output 'T07 T15 UIA concurrency, invalid input, repair limit, persistence and disable'
 Press-Control Pref1
 Press-Control EditChecks
 if((Get-Field CheckArguments).Current.Value -ne '--version' -or (Get-Field CheckTimeout).Current.Value -ne '15'){throw 'Saved checks not restored'}
 Press-Control CloseButton
 Start-Sleep -Milliseconds 400
 Press-Control ApplyChecks
 Wait-Evidence 'node.*--version.*15 s'
 Press-Control PrimaryButton
 Wait-Evidence '已更新任务'
 Press-Control Done
 Press-Control Checks
 Press-Control Retry
 $null=Wait-Control Accept
 Wait-Evidence 'node --version'
 Wait-Evidence '未验证 · 中文路径可用'
 Press-Control Accept
 $null=Wait-Control Criterion1
 if((Find-Control PrimaryButton).Current.IsEnabled){throw 'Review enabled without evidence'}
 (Wait-Control Criterion0).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
 if((Find-Control PrimaryButton).Current.IsEnabled){throw 'Partial review enabled acceptance'}
 (Wait-Control Criterion1).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
 Press-Control PrimaryButton
 Wait-Evidence '人工已通过'
 Wait-Evidence '已核验 · 确认按钮可用'
 Write-Output 'T13 T14 UIA saved project checks, restored, applied, ran node, verified two conditions and accepted'
}
