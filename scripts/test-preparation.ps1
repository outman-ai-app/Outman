# Disposable project, local processes only. Never approve launching an Agent.
function Test-ProjectPreparation {
 node "$root/tests/fixtures/projects.mjs" $testId
 if($LASTEXITCODE){throw 'Temporary project creation failed'}
 Open-TestWindow -Local
 Wait-Evidence '项目 [AB] 的历史'
 $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
 for($i=0;$i -lt 8;$i++){
  try{
   $row=(Wait-Control Tasks).FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
   $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
   break
  }catch{if($i -eq 7){throw};Start-Sleep -Milliseconds 250}
 }
 $null=Wait-Control CurrentAgent
 Press-Control Options
 Press-Control Pref1
 $git=(Wait-Control GitStatus).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 if($git.Current.ToggleState -ne 'On'){$git.Toggle()}
 Press-Control EditPreparation
 Press-Control AddCheck
 $scriptText="const f=require('fs');let n=f.existsSync('prep.txt')?Number(f.readFileSync('prep.txt')):0;f.writeFileSync('prep.txt',String(++n));console.log('准备步骤 '+n);if(n===1)process.exit(7);if(n===2)setInterval(()=>{},1000)"
 (Get-Field CheckArguments).SetValue("-e`r$scriptText")
 (Get-Field CheckTimeout).SetValue('120')
 Press-Control PrimaryButton
 Wait-Evidence '已保存准备命令，尚未执行'
 Wait-Evidence '项目准备命令\s+·\s+1'
 $git=(Wait-Control GitStatus).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
 if($git.Current.ToggleState -ne 'On'){throw 'Saving preparation reset the check selection'}
 $git.Toggle()
 Press-Control Done
 Invoke-TaskMenuItem TaskMenuPrepare '准备工作目录…'
 Wait-Evidence '只执行准备命令'
 Wait-Evidence '准备步骤.*120 s'
 Press-Control CloseButton
 Start-Sleep -Milliseconds 450
 if(Get-ChildItem -LiteralPath $dir -Recurse -Filter prep.txt){throw 'Save or cancellation executed a command'}
 Invoke-TaskMenuItem TaskMenuPrepare
 Press-Control PrimaryButton
 Wait-Evidence '工作目录准备\s+·\s+执行失败'
 function Expand-Preparation {
  $p=(Wait-Control PreparationLog).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  if($p.Current.ExpandCollapseState -eq 'Collapsed'){$p.Expand()}
 }
 Expand-Preparation
 Wait-Evidence 'exit 7'
 Wait-Evidence '准备步骤 1'
 Press-Control PrepareAgain
 Press-Control PrimaryButton
 Wait-Evidence '工作目录准备\s+·\s+准备中'
 Wait-Evidence '正在执行\s+1 / 1'
 Expand-Preparation
 Wait-Evidence '准备步骤 2'
 Press-Control Stop
 Wait-Evidence '工作目录准备\s+·\s+已取消'
 Press-Control PrepareAgain
 Press-Control PrimaryButton
 Wait-Evidence '工作目录准备\s+·\s+已完成'
 Expand-Preparation
 Wait-Evidence 'exit 0'
 Wait-Evidence '准备步骤 3'
 $files=@(Get-ChildItem -LiteralPath $dir -Recurse -Filter prep.txt)
 if($files.Count -ne 1 -or $files[0].Directory.Parent.FullName -ne (Resolve-Path "$dir/worktrees").Path -or [IO.File]::ReadAllText($files[0].FullName) -ne '3'){throw 'Unexpected task writes'}
 Close-TestWindow
 Open-TestWindow -Local
 Wait-Evidence '工作目录准备\s+·\s+已完成'
 Expand-Preparation
 Wait-Evidence '准备步骤 3'
 Press-Control New
 (Get-Field Goal).SetValue('取消准备确认并保留草稿')
 Press-Control Start
 $null=Wait-Control PreparationCommand1
 Wait-Evidence '准备并开始'
 Wait-Evidence '跳过并开始'
 Press-Control CloseButton
 Assert-Goal '取消准备确认并保留草稿'
 if(@(Get-ChildItem -Directory "$dir/worktrees").Count -ne 2){throw 'Cancelled start created another worktree'}
 Write-Output 'Preparation settings, confirmation, nonzero exit, live output, stop, retry, isolation, restart, cancelled start passed'
}
