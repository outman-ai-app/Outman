# Local mode uses a disposable profile and process-only sample credentials.
function Test-ThreadHistory {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/activity.mjs" $testId --history
 if($LASTEXITCODE){throw 'Could not prepare long conversation'}
 Open-TestWindow -Local
 Set-DemoSize 1440 810
 function Select-HistoryTask([string]$name){
  if((Wait-Control Title).Current.Name -eq $name){return}
  $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
  $rows=(Wait-Control Tasks).FindAll([Windows.Automation.TreeScope]::Descendants,$filter)
  $row=$rows|Where-Object {$_.Current.Name -like "*$name*"}|Select-Object -First 1
  if(!$row){throw "Missing history task $name"}
  $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  for($i=0;$i -lt 50;$i++){
   if((Wait-Control Title).Current.Name -eq $name){Start-Sleep -Milliseconds 500;return}
   Start-Sleep -Milliseconds 100
  }
  throw "Task switch failed: $name"
 }
 $name='梳理项目结构和启动入口'
 Select-HistoryTask $name
 $null=Wait-Control LoadReply2
 Press-Control Activity0
 $null=Wait-Control CopyCode0
 $flow=(Wait-Control Flow).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 Start-Sleep -Milliseconds 400
 $view=(Wait-Control Flow).Current.BoundingRectangle
 $header=Wait-Control FoldCode0
 foreach($percent in 0,10,20,30,40,50,60,70,80,90,100){
  $flow.SetScrollPercent(-1,$percent)
  Start-Sleep -Milliseconds 300
  $y=$header.Current.BoundingRectangle.Top
  if([double]::IsFinite($y) -and $y -gt $view.Top+15 -and $y -lt $view.Bottom-65){break}
 }
 if(![double]::IsFinite($y) -or $y -le $view.Top+15 -or $y -ge $view.Bottom-65){throw 'Visible command header could not be positioned'}
 Press-Control Earlier
 for($wait=0;$wait -lt 120 -and (Find-Control Earlier).Current.IsEnabled;$wait++){Start-Sleep -Milliseconds 100}
 for($wait=0;$wait -lt 600;$wait++){
  $earlier=Find-Control Earlier
  if(!$earlier -or $earlier.Current.IsEnabled){break}
  Start-Sleep -Milliseconds 100
 }
 if($wait -ge 600){throw 'Earlier page did not finish'}
 Start-Sleep -Milliseconds 450
 if(!(Find-Control CopyCode0)){throw 'Paging collapsed an expanded command group'}
 $after=(Wait-Control FoldCode0).Current.BoundingRectangle.Top
 Write-Output "Visible command header before and after paging: $y -> $after"
 if(![double]::IsFinite($after) -or [math]::Abs($after-$y) -gt 3){throw 'Paging displaced command output'}
 for($page=0;$page -lt 10 -and (Find-Control Earlier);$page++){
  Press-Control Earlier
  for($wait=0;$wait -lt 120 -and (Find-Control Earlier).Current.IsEnabled;$wait++){Start-Sleep -Milliseconds 100}
  for($wait=0;$wait -lt 600;$wait++){
   $earlier=Find-Control Earlier
   if(!$earlier -or $earlier.Current.IsEnabled){break}
   Start-Sleep -Milliseconds 100
  }
  if($wait -ge 600){throw "Earlier history page $($page+2) did not finish"}
 }
 $null=Wait-Control CopyReply1
 Press-Control WrapCode0
 $null=Wait-Control '自动换行' -ByName
 $flow.SetScrollPercent(-1,43)
 Start-Sleep -Milliseconds 450
 $prior=$flow.Current.VerticalScrollPercent
 if([math]::Abs($prior-43) -gt 1){throw 'Unable to position within history'}
 Select-HistoryTask '对照任务甲'
 Select-HistoryTask '对照任务乙'
 Select-HistoryTask $name
 $null=Wait-Control CopyReply1
 $null=Wait-Control CopyCode0
 $null=Wait-Control '自动换行' -ByName
 $restored=$flow.Current.VerticalScrollPercent
 Write-Output "Three-task history offset: $prior -> $restored"
 if([math]::Abs($restored-$prior) -gt 1){throw 'Lost reading position across tasks'}
 Press-Control Latest
 Start-Sleep -Milliseconds 400
 if($flow.Current.VerticalScrollPercent -lt 99){throw 'Cannot return to latest'}
}
function Test-ActivityHistory {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/activity.mjs" $testId
 if($LASTEXITCODE){throw 'Could not prepare activity fixture'}
 Open-TestWindow -Local
 Set-DemoSize 1230 800
 $null=Wait-Control LoadReply2
 if(Find-Control CopyReply2){throw 'Partial reply offered for copying'}
 for($page=0;$page -lt 10;$page++){
  $texts=$window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name}
  if(($texts -join ' ') -match '入口位于 main.cpp'){break}
  if(!(Find-Control Earlier)){throw 'Earlier history ended before the first reply was loaded'}
  Press-Control Earlier
  for($wait=0;$wait -lt 120 -and (Find-Control Earlier).Current.IsEnabled;$wait++){Start-Sleep -Milliseconds 100}
  for($wait=0;$wait -lt 600;$wait++){
   $earlier=Find-Control Earlier
   if(!$earlier -or $earlier.Current.IsEnabled){break}
   Start-Sleep -Milliseconds 100
  }
  if($wait -ge 600){throw "Activity history page $($page+1) did not finish"}
 }
 Press-Control Checks
 $null=Wait-Control ReviewTurn1
 Press-Control ReviewTurn1
 Wait-Evidence '入口位于 main.cpp'
 $null=Wait-Control CopyReply1
 $null=Wait-Control CopyReply2
 Wait-Evidence '运行项目测试.*shipping.test.mjs'
 $operation=(Wait-Control ApprovalHistory_nodecheck).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($operation.Current.ExpandCollapseState -ne 'Collapsed'){throw 'Approval command expanded on entry'}
 $operation.Expand()
 Wait-Evidence 'pwsh.exe.*node --test shipping.test.mjs'
 Wait-Evidence '审批末尾标记'
 $operation.Collapse()
 Write-Output 'Approval purpose visible and underlying PowerShell command collapsed until expanded'
 Wait-Evidence '已编辑 2 个文件.*已运行 2 条命令'
 Wait-Evidence '1 项失败'
 if(Find-Control CopyCode0){throw 'Tool output expanded by default'}
 $flow=(Wait-Control Flow).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 Start-Sleep -Milliseconds 450
 $line=$window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) | Where-Object {$_.Current.Name -match '入口位于 main.cpp'} | Select-Object -First 1
 $first=$line.Current.BoundingRectangle
 Save-LayoutShot review-first
 $view=(Wait-Control Flow).Current.BoundingRectangle
 Write-Output "First reply: $first in $view, scroll $($flow.Current.VerticalScrollPercent)"
 if(!$line -or $first.IsEmpty -or $first.Top -lt $view.Top -or $first.Bottom -gt $view.Bottom){throw 'First turn not in view'}
 Press-Control ReviewTurn2
 $null=Wait-Control '2 个文件变更' -ByName
 Save-LayoutShot activity-review
 Press-Control Activity0
 $null=Wait-Control CopyCode0
 Wait-Evidence '137 行'
 Wait-Evidence '173 行'
 function Assert-ThreadScroll {
  $container=Wait-Control Flow
  $scrollable=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::IsScrollPatternAvailableProperty,$true)
  foreach($nested in $container.FindAll([Windows.Automation.TreeScope]::Descendants,$scrollable)){
   if($nested.GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern).Current.VerticallyScrollable){throw 'Unexpected nested vertical scroll region'}
  }
  foreach($position in 70,9){
   $flow.SetScrollPercent(-1,$position)
   Start-Sleep -Milliseconds 350
   $prior=$flow.Current.VerticalScrollPercent
   $flow.Scroll([Windows.Automation.ScrollAmount]::NoAmount,[Windows.Automation.ScrollAmount]::LargeDecrement)
   Start-Sleep -Milliseconds 400
   Write-Output "Conversation scroll: $prior -> $($flow.Current.VerticalScrollPercent)"
   if($flow.Current.VerticalScrollPercent -ge $prior){throw 'Cannot scroll conversation'}
  }
  $flow.SetScrollPercent(-1,0)
  Start-Sleep -Milliseconds 400
  if($flow.Current.VerticalScrollPercent -gt 1){throw 'Cannot scroll to the start'}
 }
 Assert-ThreadScroll
 Press-Control WrapCode0
 $null=Wait-Control '自动换行' -ByName
 Assert-ThreadScroll
 Press-Control WrapCode0
 Press-Control Activity0
 Start-Sleep -Milliseconds 300
 if(Find-Control CopyCode0){throw 'Tool output did not collapse'}
 Press-Control Accept
 $null=Wait-Control ReviewNotes
 Wait-Evidence '2 个文件变更 · 未执行自动检查'
 Save-LayoutShot review-decision
 Press-Control CloseButton
 Start-Sleep -Milliseconds 350
 Press-Control Accept
 (Get-Field ReviewNotes).SetValue('请补充测试覆盖')
 Press-Control SecondaryButton
 Wait-Evidence '已退回修改'
 Wait-Evidence '请补充测试覆盖'
 $null=Wait-Control Repair
 Write-Output 'Activity grouping, 137 and 173 lines, both wrap modes, paging, review navigation, cancellation and return passed'
}
function Test-TrustProject {
 . "$PSScriptRoot/test-layout.ps1"
 Open-TestWindow -Local
 $folder='Maple Studio'
 $repo=Join-Path $dir $folder
 git init -q -b main $repo
 if($LASTEXITCODE){throw 'Test repository init failed'}
 git -C $repo -c user.name=Test -c user.email=test@example.invalid -c commit.gpgsign=false commit -qm initial --allow-empty
 if($LASTEXITCODE){throw 'Test repository commit failed'}
 Set-DemoSize 1100 720
 Press-Control Theme
 Invoke-TestPicker Choose $folder
 if((Wait-Control TrustPath).Current.Name -cne $repo){throw 'Unexpected trust path'}
 $null=Wait-Control '信任并打开' -ByName
 Save-LayoutShot trust-project
 Press-Control CloseButton
 Start-Sleep -Milliseconds 480
 if(Find-Control ProjectPicker){throw 'Project added after cancellation'}
 $null=Wait-Control ChatLabel
 Press-Control Language
 Press-Control Theme
 Set-DemoSize 480 720
 Invoke-TestPicker Choose $folder
 $null=Wait-Control 'Trust and open' -ByName
 Assert-WithinWindow TrustPath
 Assert-WithinWindow PrimaryButton
 Save-LayoutShot trust-narrow
 Press-Control PrimaryButton
 Start-Sleep -Milliseconds 500
 Set-DemoSize 1100 720
 Wait-Evidence 'Maple Studio'
 $null=Wait-Control ProjectPicker
 if((Wait-Control Location).Current.Name -cne $folder){throw 'Incorrect project selected'}
 Write-Output 'Project trust: verified folder, cancel, accept, dark Chinese and narrow English'
}
function Test-PlainChat {
 . "$PSScriptRoot/test-layout.ps1"
 $si=[Diagnostics.ProcessStartInfo]::new((Get-Command node.exe).Source)
 $si.ArgumentList.Add("$root/tests/fixtures/chat.mjs")
 $si.ArgumentList.Add($testId)
 $si.UseShellExecute=$false
 $si.CreateNoWindow=$true
 $si.RedirectStandardInput=$true
 $server=[Diagnostics.Process]::Start($si)
 try{
  for($i=0;$i -lt 100 -and !(Test-Path "$dir/chat-ready");$i++){
   if($server.HasExited){throw 'Chat fixture exited'}
   Start-Sleep -Milliseconds 100
  }
  if(!(Test-Path "$dir/chat-ready")){throw 'Chat fixture not ready'}
  Open-TestWindow -Local
  $null=Wait-Control ChatLabel
  if((Find-Control PermissionPicker) -or (Find-Control CollaborationPicker)){throw 'Project controls in chat'}
  if((Get-Field ComposerModel).Current.Value -ne 'gpt-6.3-astra'){throw 'Missing chat model'}
  if($Screenshots){Set-DemoSize 1360 790;Press-Control Theme}
  Press-Control RunOptions
  foreach($i in 0..7){$null=Wait-Control "Effort$i"}
  if($Screenshots){Save-LayoutShot chat-effort (Wait-Control Effort3)}
  Press-Control Effort3
  $null=Wait-Control '思考强度 · 高' -ByName
  (Get-Field Goal).SetValue('你好')
  (Wait-Control Goal).SetFocus()
  Assert-ReaderLabel Start '发送' 'Shift+Enter'
  Wait-Evidence 'Shift\+Enter 发送'
  if($Screenshots){Save-LayoutShot chat-start}
  if(![DemoLayout]::ShiftEnter($proc.MainWindowHandle,$proc.Id)){throw 'Chat input not focused'}
  $null=Wait-Control '正在思考' -ByName
  $before=(Wait-Control WaitElapsed).Current.Name
  if($before -notmatch '^(\d+) 秒$'){throw "Unexpected elapsed time $before"}
  $startSeconds=[int]$Matches[1]
  if($Screenshots){Save-LayoutShot chat-wait;Save-LayoutShot chat-wave}
  Start-Sleep -Milliseconds 1150
  if((Wait-Control WaitElapsed).Current.Name -notmatch '^(\d+) 秒$' -or [int]$Matches[1] -le $startSeconds){throw 'Elapsed time did not advance'}
  Wait-Evidence '你好！有什么可以帮你的'
  Wait-Evidence '已回复'
  if(Find-Control WaitPhase){throw 'Wait animation still shown after answer'}
  Write-Output 'Live elapsed time, processing label and completion passed'
  if((Find-Control Inspector) -or (Find-Control Console) -or (Find-Control Accept)){throw 'Project actions in chat'}
  Close-TestWindow
  Open-TestWindow -Local
  Wait-Evidence '你好！有什么可以帮你的'
  (Get-Field Goal).SetValue('我刚才说了什么？')
  Press-Control Send
  Wait-Evidence '你刚才说了“你好”'
  Wait-Evidence '已回复'
  $bubble=Wait-Control '我刚才说了什么？' -ByName
  $r=$bubble.Current.BoundingRectangle
  $bounds=$window.Current.BoundingRectangle
  if($r.Right -gt $bounds.Right -or $r.Left -lt $bounds.Left){throw 'Message extends outside window'}
  if($Screenshots){Save-LayoutShot chat-followup}
  $picker=(Wait-Control ComposerModel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $picker.Expand()
  (Wait-Control 'local-alternate' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
  (Get-Field Goal).SetValue('切换后继续')
  Press-Control Send
  Wait-Evidence '已用新模型接续历史'
  Wait-Evidence '已回复'
  Close-TestWindow
  Open-TestWindow -Local
  Wait-Evidence '已用新模型接续历史'
  if((Get-Field ComposerModel).Current.Value -ne 'local-alternate'){throw 'Lost switched model'}
  Wait-Evidence 'codex.*gpt-6.3-astra'
  Wait-Evidence 'codex.*local-alternate'
  Write-Output 'Changed model reached local upstream with history, persisted across restart and retained original turn labels'
  (Get-Field Goal).SetValue('分段输出')
  Press-Control Send
  Wait-Evidence '第一段结束'
  $flow=(Wait-Control Flow).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
  Start-Sleep -Milliseconds 400
  if($flow.Current.VerticalScrollPercent -lt 99){throw 'Initial stream did not follow the tail'}
  $flow.SetScrollPercent(-1,0)
  $null=Wait-Control Latest
  Press-Control FoldCode0
  Wait-Evidence '展开 JavaScript'
  Start-Sleep -Milliseconds 300
  $history=(Wait-Control CopyMessage1).GetRuntimeId() -join '.'
  $code=(Wait-Control FoldCode0).GetRuntimeId() -join '.'
  $top=(Wait-Control CopyMessage1).Current.BoundingRectangle.Top
  $null=New-Item -ItemType File -Path "$dir/continue-1"
  Wait-Evidence '第二段结束'
  Start-Sleep -Milliseconds 300
  if(((Wait-Control CopyMessage1).GetRuntimeId() -join '.') -ne $history){throw 'Rebuilt earlier message during streaming'}
  if(((Wait-Control FoldCode0).GetRuntimeId() -join '.') -ne $code){throw 'Rebuilt completed code block'}
  if([math]::Abs((Wait-Control CopyMessage1).Current.BoundingRectangle.Top-$top) -gt 2 -or $flow.Current.VerticalScrollPercent -gt 1){throw 'Reading position changed'}
  Wait-Evidence '展开 JavaScript'
  Press-Control Latest
  Start-Sleep -Milliseconds 350
  if($flow.Current.VerticalScrollPercent -lt 99){throw 'Jump to latest failed'}
  $null=New-Item -ItemType File -Path "$dir/continue-2"
  $null=Wait-Control CopyReply4
  Wait-Evidence '流式输出完成'
  Wait-Evidence '展开 JavaScript'
  Start-Sleep -Milliseconds 400
  if($flow.Current.VerticalScrollPercent -lt 99){throw 'Lost tail on completion'}
  Write-Output 'Stream retained earlier controls, code folding, reading position and latest follow'
  if(Test-Path "$dir/worktrees"){throw 'Unexpected worktree'}
  Write-Output 'Chat without project: seven efforts plus Auto, high, Shift+Enter, real Codex with local endpoint, restart, context and send button passed'
  Invoke-TaskMenuItem TaskMenuArchive
  Wait-Evidence '\[归档\]'
  Assert-WithinWindow ChatActions0
  Press-Control ChatActions0
  $item=Wait-Control TaskMenuDelete
  if($Screenshots){Save-LayoutShot chat-delete $item}
  Press-Control TaskMenuDelete
  Press-Control CloseButton
  Start-Sleep -Milliseconds 400
  Wait-Evidence '\[归档\]'
  Press-Control ChatActions0
  Press-Control TaskMenuDelete
  Press-Control PrimaryButton
  Wait-Evidence '暂无对话'
  Close-TestWindow
  Open-TestWindow -Local
  Wait-Evidence '暂无对话'
  if(Find-Control ChatActions0){throw 'Chat reappeared after restart'}
  Write-Output 'Archived chat menu, cancel, delete and restart passed'
 }finally{
  $server.StandardInput.Close()
  if(!$server.WaitForExit(4000)){$server.Kill()}
 }
}
function Test-LocalProjects {
 function Select-TestProject([string]$name){
  $selector=(Wait-Control ProjectPicker).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $selector.Expand()
  $entry=Wait-Control "$name · $(Join-Path $dir $name)" -ByName
  $entry.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($selector.Current.ExpandCollapseState -ne 'Collapsed'){$selector.Collapse()}
  Wait-Evidence "$name 的历史"
  if((Wait-Control Location).Current.Name -ne $name -or (Wait-Control Count).Current.Name -ne '1'){throw "History mixed for $name"}
 }
 node "$root/tests/fixtures/projects.mjs" $testId
 if($LASTEXITCODE){throw 'Failed to prepare disposable repositories'}
 Open-TestWindow -Local
 Wait-Evidence '项目 [AB] 的历史'
 Assert-WithinWindow ProjectPicker
 $first=(Wait-Control Location).Current.Name
 $other=if($first -eq '项目 A'){'项目 B'}else{'项目 A'}
 Press-Control New
 (Get-Field Goal).SetValue('草稿甲')
 Press-Control Options; Press-Control Pref1
 Press-Control BranchMenu
 (Wait-Control '发布/一' -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
 if((Get-Field BaseRef).Current.Value -ne 'refs/heads/发布/一'){throw 'Branch selection failed'}
 (Wait-Control GitStatus).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()
 Press-Control Done
 Select-TestProject $other
 Assert-Goal '^$'
 (Get-Field Goal).SetValue('草稿乙')
 Press-Control Options; Press-Control Pref1
 if((Get-Field BaseRef).Current.Value -ne 'HEAD' -or
    (Wait-Control GitStatus).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Current.ToggleState -ne 'Off'){throw 'Settings leaked into second project'}
 Press-Control Done
 Select-TestProject $first
 Assert-Goal '^草稿甲$'
 Press-Control GoBack; Assert-Goal '^草稿乙$'
 Press-Control GoForward; Assert-Goal '^草稿甲$'
 Press-Control Options; Press-Control Pref1
 if((Get-Field BaseRef).Current.Value -ne 'refs/heads/发布/一' -or
    (Wait-Control GitStatus).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Current.ToggleState -ne 'On'){throw 'First project settings lost'}
 Press-Control Done
 Select-TestProject $other
 Close-TestWindow
 Open-TestWindow -Local
 Wait-Evidence "$other 的历史"
 Assert-Goal '^$'
 if((Wait-Control Location).Current.Name -ne $other -or (Find-Control Send)){throw 'New task selection lost on restart'}
 Test-PlanProjectSwitch $other $first
 # The first history refresh can replace a realized row after restart.
 $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
 for($attempt=0;$attempt -lt 5;$attempt++){
  try{
   $row=(Wait-Control Tasks).FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
   if($row){
    $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
    break
   }
  }catch [Windows.Automation.ElementNotAvailableException]{
   if($proc.HasExited){throw}
  }
  Start-Sleep -Milliseconds 150
 }
 $null=Wait-Control CurrentAgent
 Close-TestWindow
 Open-TestWindow -Local
 $null=Wait-Control CurrentAgent
 if((Wait-Control Location).Current.Name -ne $other){throw 'Selected task lost on restart'}
 Press-Control Options; Press-Control Pref3
 Wait-Evidence '当前可设置运行时限'
 if((Find-Control Cap).Current.IsEnabled){throw 'Unpriced task accepted a cap'}
 (Get-Field Rates).SetValue('2000000,500000,1000000,8000000')
 (Get-Field Cap).SetValue('2000000')
 Wait-Evidence '新软预算.*2\.000000'
 (Get-Field Rates).SetValue('')
 Wait-Evidence '请先填写四项单价'
 if((Find-Control Budget).Current.IsEnabled){throw 'Unpriced cap allowed'}
 (Get-Field Cap).SetValue('')
 (Get-Field Seconds).SetValue('45')
 Press-Control Budget
 Wait-Evidence '预算设置已保存'
 Press-Control Done
 Press-Control Options; Press-Control Pref3
 Wait-Evidence '45 s'
 if((Find-Control Cap).Current.IsEnabled){throw 'Cleared price was persisted'}
 Press-Control Done
 Write-Output 'T12 UIA unpriced cap disabled, rates removed, time-only budget saved and reopened'
 $selector=(Wait-Control ProjectPicker).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $selector.Expand()
 (Wait-Control '普通对话' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 $null=Wait-Control ChatLabel
 Wait-Evidence '暂无对话'
 if(Find-Control Count){throw 'Project history leaked into chat'}
 (Get-Field Goal).SetValue('对话草稿')
 Select-TestProject $other
 Assert-Goal '^$'
 Press-Control GoBack
 Assert-Goal '^对话草稿$'
 Press-Control GoForward
 Assert-Goal '^$'
 Write-Output 'T01/T02 UIA local project history, branch selection, draft isolation, navigation and restart'
 Close-TestWindow
 # Restrict only the child processes launched by this test. Never change user settings.
 $savedPath=$env:Path
 $savedAppData=$env:APPDATA
 $gitDir=Split-Path (Get-Command git.exe).Source
 try{
  $env:APPDATA=$dir
  $env:Path="$env:SystemRoot\System32"
  Open-TestWindow -Local
  Wait-Evidence '请安装 Git for Windows'
  Press-Control New
  (Get-Field Goal).SetValue('缺少 Git')
  if((Find-Control Start).Current.IsEnabled){throw 'Submission enabled without Git'}
  Close-TestWindow
  $env:Path="$gitDir;$env:SystemRoot\System32"
  Open-TestWindow -Local
  Wait-Evidence '选择所需的 CLI'
  (Get-Field Goal).SetValue('缺少 CLI')
  if((Find-Control Start).Current.IsEnabled){throw 'Submission enabled without a CLI'}
  Press-Control Options; Press-Control Pref2; $null=Wait-Control CLI
  Close-TestWindow
 }finally{
  $env:Path=$savedPath
  $env:APPDATA=$savedAppData
 }
 # Simulate the saved repository having an unborn HEAD on reopen.
 git -C (Join-Path $dir $other) symbolic-ref HEAD refs/heads/unborn
 if($LASTEXITCODE){throw 'Could not prepare unborn HEAD'}
 Open-TestWindow -Local
 Wait-Evidence '暂无提交'
 Select-TestProject $first
 if(Find-Control ErrorText){throw 'Old project error still visible'}
 Close-TestWindow
 Write-Output 'T01 UIA missing Git, missing CLI, unborn HEAD and recovery by project switch'
}

function Edit-SavedProvider([string]$Name) {
 (Wait-Control "编辑 $Name" -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
 $null=Wait-Control '编辑服务商' -ByName
}
function Select-ModelTag([string]$Name) {
 (Wait-Control $Name -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
}
function Test-FailedTurn {
 node "$root/tests/fixtures/failed-turn.mjs" $testId
 if($LASTEXITCODE){throw 'Failed to prepare turn history'}
 Open-TestWindow -Local
 if($Screenshots){
  . "$PSScriptRoot/test-layout.ps1"
  Set-DemoSize 1360 790
 }
 $null=Wait-Control RetryWithModel
 $null=Wait-Control '协作模式 · 计划' -ByName
 Wait-Evidence '已检查项目结构'
 $null=Wait-Control CopyMessage1
 $null=Wait-Control CopyReply1
 if(Find-Control CopyReply2){throw 'Empty failure offered for copying'}
 Press-Control EditMessage1
 Assert-Goal '^检查项目结构$'
 Press-Control EditMessage2
 $null=Wait-Control PrimaryButton
 Press-Control CloseButton
 for($i=0;$i -lt 50 -and (Find-Control PrimaryButton);$i++){Start-Sleep -Milliseconds 100}
 if(Find-Control PrimaryButton){throw 'Draft confirmation did not close'}
 Assert-Goal '^检查项目结构$'
 Press-Control EditMessage2
 Press-Control PrimaryButton
 Assert-Goal '^列出建议补充的测试$'
 $null=Wait-Control RetryWithModel
 if(Find-Control Turn3){throw 'Editing sent a new message'}
 (Get-Field Goal).SetValue('')
 $transcript=(Wait-Control Flow).FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)
 if($transcript|Where-Object {$_.Current.AutomationId -like 'TurnUsage_*' -or $_.Current.Name -match '输入 210|用量未知|费用未知|缓存读/写|实付'}){throw 'Per-turn cost or tokens are visible in the transcript'}
 Press-Control Usage
 $null=Wait-Control UsageDetails
 if(Find-Control UsageRow0){throw 'Details not collapsed initially'}
 Press-Control UsageDetails
 Wait-Evidence '输入 210.*输出 41.*缓存读取 25.*缓存写入 0'
 Wait-Evidence 'USD 0\.001200.*已支付'
 Wait-Evidence '实付'
 if((Wait-Control Total1).Current.Name -ne '1' -or (Find-Control UsageRow1)){throw 'Failed attempt produced a spurious usage record'}
 Press-Control GoBack
 $null=Wait-Control RetryWithModel
 if($Screenshots){Save-LayoutShot run-recovery}
 Press-Control RetryWithModel
 Assert-Goal '^列出建议补充的测试$'
 $null=Wait-Control '协作模式 · 计划' -ByName
 $null=Wait-Control '思考强度 · 自动' -ByName
 if((Get-Field ComposerModel).Current.Value){throw 'Retry preselected a model'}
 if((Wait-Control Count).Current.Name -ne '1'){throw 'Retry created a duplicate task'}
 $null=Wait-Control RetryHint
 if($Screenshots){Save-LayoutShot run-retry}
 (Get-Field Goal).SetValue('')
 Start-Sleep -Milliseconds 250
 if(Find-Control RetryHint){throw 'Retry hint survived clearing the draft'}
 Press-Control GoBack
 $null=Wait-Control RetryWithModel
 Write-Output 'Clean transcript, detailed usage on dashboard, retry draft and original task passed'
 Press-Control New
 Test-RunOptions
}
function Test-RunOptions {
 function Pick-RunOption($button,$entry,$shot=''){
  for($attempt=0;$attempt -lt 3;$attempt++){
   if(!(Find-Control $entry)){
    (Wait-Control $button).SetFocus()
    Press-Control $button
   }
   for($i=0;$i -lt 15;$i++){
    $item=Find-Control $entry
    if($item -and $item.Current.IsEnabled){
     if($Screenshots -and $shot){Save-LayoutShot $shot $item}
     if($entry -eq 'FastMode'){$item.GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle()}
     else{$item.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()}
     Start-Sleep -Milliseconds 180
     return
    }
    Start-Sleep -Milliseconds 100
   }
  }
  throw "Missing run option $entry"
 }
 Pick-RunOption CollaborationPicker ModeDefault
 $null=Wait-Control '权限模式 · 工作区访问' -ByName
 if($Screenshots){
  (Wait-Control Goal).SetFocus()
  if(![DemoLayout]::ShiftTab($proc.MainWindowHandle,$proc.Id)){throw 'No focus for Shift+Tab'}
  $null=Wait-Control '权限模式 · 自动审查' -ByName
  Pick-RunOption PermissionPicker Permission1
 }
 # An unrecognized model cannot inherit priority or force an effort.
 function Select-RunModel($name){
  $selector=(Wait-Control ComposerModel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $selector.Expand()
  (Wait-Control $name -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($selector.Current.ExpandCollapseState -ne 'Collapsed'){$selector.Collapse()}
  (Wait-Control Goal).SetFocus()
 }
 Select-RunModel 'gpt-6.3-astra'
 Pick-RunOption RunOptions Effort3
 Pick-RunOption RunOptions FastMode run-effort
 $null=Wait-Control '思考强度 · 高 · 快速模式' -ByName
 Pick-RunOption CollaborationPicker ModePlan run-collaboration
 $null=Wait-Control '协作模式 · 计划' -ByName
 $null=Wait-Control '权限模式 · 只读' -ByName
 Pick-RunOption PermissionPicker Permission2 run-permissions
 $null=Wait-Control '权限模式 · 自动审查' -ByName
 $null=Wait-Control '协作模式 · 默认' -ByName
 Pick-RunOption PermissionPicker Permission3
 $null=Wait-Control '权限模式 · 完全访问' -ByName
 Pick-RunOption CollaborationPicker ModePlan
 Pick-RunOption CollaborationPicker ModeDefault
 $null=Wait-Control '权限模式 · 工作区访问' -ByName
 if($Screenshots){
  (Wait-Control Goal).SetFocus()
  Set-DemoSize 480 720
  foreach($id in 'PermissionPicker','CollaborationPicker','RunOptions'){Assert-WithinWindow $id}
  Save-LayoutShot run-narrow
  # Leave room for the separate WinUI popup in the window-only capture.
  Set-DemoSize 1360 790
 }
 Select-RunModel 'sample-default'
 $null=Wait-Control '思考强度 · 自动' -ByName
 Press-Control RunOptions
 $null=Wait-Control Effort0
 if((Find-Control Effort1) -or (Find-Control FastMode).Current.IsEnabled){throw 'Unknown model offered unavailable controls'}
 if($Screenshots){Save-LayoutShot run-unknown (Wait-Control Effort0)}
 Press-Control Effort0
 Write-Output 'Codex composer reasoning, fast, collaboration and permission controls passed'
}
function Assert-ProtocolSupport($id,$expected){
 $state=(Wait-Control $id).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Current.ToggleState
 if($state -ne $expected){throw "Unexpected $id state $state"}
}
function Test-ProviderSetup {
 function Select-ProviderOption($id,$value){
  $picker=(Wait-Control $id).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $picker.Expand()
  (Wait-Control $value -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 }
 Press-Control AllProviders
 (Get-Field ProviderSearch).SetValue('missing-provider')
 Wait-Evidence '没有匹配的服务商'
 (Get-Field ProviderSearch).SetValue('proxy')
 $null=Wait-Control Provider_codeproxy
 Press-Control AllProviders
 Press-Control CustomProvider
 $null=Wait-Control ChannelName
 if($Screenshots){Save-LayoutShot provider-custom}
 Press-Control ChangeProvider
 Press-Control ImportProvider
 (Get-Field ImportLink).SetValue('https://example.invalid/v1?key=invalid')
 Press-Control ApplyImport
 Wait-Evidence '链接无效'
 $target=Join-Path $dir 'provider-port'
 $fixture=Start-Process -FilePath (Get-Command node.exe).Source -ArgumentList @('tests/fixtures/provider-http.mjs',('"' + $target + '"')) -WorkingDirectory $root -WindowStyle Hidden -PassThru
 try{
  for($i=0;$i -lt 50 -and !(Test-Path $target);$i++){Start-Sleep -Milliseconds 100}
  $base='http://127.0.0.1:'+([int](Get-Content $target -Raw))
  $null=New-Item -ItemType Directory -Path "$dir/codex"
  @("model_provider = 'Local'","model = 'sample-model'","[model_providers.Local]","wire_api = 'responses'","base_url = '$base/restricted/v1'") | Set-Content "$dir/codex/config.toml" -Encoding utf8NoBOM
  (Get-Field ImportLink).SetValue("outman://provider?baseURL=$([uri]::EscapeDataString("$base/restricted/v1"))&name=Restricted&protocol=responses")
  Press-Control ApplyImport
  Wait-Evidence ([regex]::Escape(([uri]$base).Authority))
  (Get-Field Secret).SetValue('sample-'+[guid]::NewGuid().ToString('N'))
  Press-Control CheckProvider
  Wait-Evidence '模型列表请求被拒绝（403）'
  if(Find-Control ModelTag_0){throw 'Restricted list selectable'}
  if($Screenshots){Save-LayoutShot provider-restricted}
  Press-Control UseCodexModel
  if((Get-Field Model).Current.Value -ne 'sample-model'){throw 'Local Codex model not imported'}
  (Get-Field Model).SetValue('sample-default')
  Press-Control AddChannel
  $null=Wait-Control '编辑 Restricted' -ByName
  if(Find-Control TestChat){throw 'Separate chat test is still visible'}
  Press-Control Done
  Press-Control New
  $null=Wait-Control ComposerChannel
  function Assert-ChannelSelection($id,$expected){
   $selected=(Wait-Control $id).GetCurrentPattern([Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()
   if($selected.Count -ne 1 -or $selected[0].Current.Name -ne $expected){throw "Wrong selection in $id, expected $expected"}
  }
  Assert-ChannelSelection ComposerChannel 'Restricted'
  function Assert-Model($expected){
   for($attempt=0;$attempt -lt 15;$attempt++){
    $value=(Get-Field ComposerModel).Current.Value
    if($value -eq $expected){return}
    Start-Sleep -Milliseconds 100
   }
   if($value -ne $expected){throw "Expected model '$expected', got '$value'"}
  }
  Assert-Model 'sample-default'
  Select-ProviderOption ComposerModel 'sample-model'
  Assert-Model 'sample-model'
  (Wait-Control Goal).SetFocus()
  if($Screenshots){
   Save-LayoutShot composer-channel
   $selector=(Wait-Control ComposerModel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
   $selector.Expand()
   Save-LayoutShot composer-models (Wait-Control 'sample-default' -ByName)
   $selector.Collapse()
   (Wait-Control Goal).SetFocus()
   Set-DemoSize 480 720
   Assert-WithinWindow ComposerChannel
   Assert-WithinWindow ComposerModel
   foreach($id in 'ChatLabel','RunOptions'){Assert-WithinWindow $id}
   Save-LayoutShot composer-channel-narrow
   Set-DemoSize 1360 790
  }
  (Get-Field Goal).SetValue('切换渠道时保留草稿')
  $modelBox=Wait-Control ComposerModel
  $modelBox.SetFocus()
  $editor=$modelBox.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::Edit))
  if(!$editor){throw 'Model input unavailable'}
  $editor.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).SetValue('manual-model')
  (Wait-Control Goal).SetFocus()
  Start-Sleep -Milliseconds 200
  Assert-Model 'manual-model'
  Select-ProviderOption ComposerChannel 'CLI 默认认证'
  if(Find-Control ComposerModel){throw 'Model leaked to default CLI'}
  Press-Control Options; Press-Control Pref4
  if((Find-Control Channel) -or (Find-Control EditChannel)){throw 'Duplicate settings selector'}
  Press-Control Done
  Select-ProviderOption ComposerChannel 'Restricted'
  Assert-Model 'sample-default'
  Assert-Goal '切换渠道时保留草稿'
  (Get-Field Goal).SetValue('')
  Press-Control Options; Press-Control Pref4
  $null=Wait-Control '第三方服务商' -ByName
  Write-Output 'T08 composer selects channel, switch keeps draft, no test chat action'
  Edit-SavedProvider Restricted
  if((Get-Field Model).Current.Value -ne 'sample-default'){throw 'Model lost after restricted list'}
  Press-Control CloseChannel
  Press-Control ImportProvider
  Write-Output 'T08 Bearer model list denied, matching local Codex model, save and reopen'
  (Get-Field ImportLink).SetValue("outman://provider?baseURL=$([uri]::EscapeDataString($base))&name=Gateway&protocol=responses")
  Press-Control ApplyImport
  if((Get-Field ChannelName).Current.Value -ne 'Gateway' -or (Get-Field Endpoint).Current.Value -ne $base){throw 'Import mismatch'}
  Press-Control Advanced
  Select-ProviderOption AuthMode '无需密钥'
  Select-ProviderOption BalanceMode '自动探测'
  Select-ProviderOption QuotaMode '外部额度 v1 · 只读 GET'
  (Get-Field QuotaUrl).SetValue("$base/quota")
  Press-Control CheckProvider
  Wait-Evidence '12.5 USD'
  Wait-Evidence 'Daily 3 / 5'
  Select-ModelTag 'sample-model'
  if((Get-Field Model).Current.Value -ne 'sample-model'){throw 'Selected model not applied'}
  Press-Control AddChannel
  $null=Wait-Control '编辑 Gateway' -ByName
  Press-Control Done
  Assert-ChannelSelection ComposerChannel 'Gateway'
  Assert-Model 'sample-model'
  Select-ProviderOption ComposerModel 'sample-2'
  Assert-Model 'sample-2'
  Press-Control Options; Press-Control Pref4
  Edit-SavedProvider Gateway
  Press-Control Advanced
  if((Get-Field QuotaUrl).Current.Value -ne "$base/quota"){throw 'Quota configuration lost'}
  Press-Control AddHeader
  (Get-Field ExtraName).SetValue('X-Team')
  $script:privateValue=[guid]::NewGuid().ToString()
  (Get-Field ExtraValue).SetValue($privateValue)
  Press-Control AddChannel
  Wait-Evidence '密钥仅在本次运行中可用'
  Edit-SavedProvider Gateway
  Press-Control Advanced
  if((Get-Field ExtraName).Current.Value -ne 'X-Team'){throw 'Header name lost'}
  (Get-Field ExtraValue).SetValue($privateValue)
  (Get-Field Endpoint).SetValue("$base/v1")
  if((Get-Field Endpoint).Current.Value -ne "$base/v1"){throw 'Endpoint edit lost'}
  Start-Sleep -Milliseconds 250
  Press-Control CheckProvider
  Wait-Evidence '请求头缺少名称'
  Press-Control CloseChannel
  Press-Control ImportProvider
  (Get-Field ImportLink).SetValue("outman://provider?baseURL=$([uri]::EscapeDataString("$base/available/v1"))&name=Available&protocol=responses")
  Press-Control ApplyImport
  $script:discoveryKey='sample-'+[guid]::NewGuid().ToString('N')
  (Get-Field Secret).SetValue($discoveryKey)
  if((Get-Field Model).Current.Value){throw 'Unexpected model on imported channel'}
  Press-Control AddChannel
  $null=Wait-Control '编辑 Available' -ByName
  Press-Control Done
  Assert-ChannelSelection ComposerChannel 'Available'
  Assert-Model ''
  $selector=(Wait-Control ComposerModel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $selector.Expand()
  Wait-Evidence '已更新模型 · 19'
  if($selector.Current.ExpandCollapseState -ne 'Collapsed'){$selector.Collapse()}
  Select-ProviderOption ComposerModel 'test-model-2'
  Assert-Model 'test-model-2'
  Press-Control RefreshModels
  Start-Sleep -Milliseconds 300
  $null=Wait-Control RefreshModels
  Wait-Evidence '已更新模型 · 19'
  Assert-Model 'test-model-2'
  if($Screenshots){
   $selector.Expand()
   Save-LayoutShot synced-models (Wait-Control 'test-model-1' -ByName)
   $selector.Collapse()
  }
  Press-Control Options; Press-Control Pref4
  if((Wait-Control '编辑 Available' -ByName).Current.HelpText -notmatch '19 个模型'){throw 'Count missing on saved card'}
  if($Screenshots){Save-LayoutShot saved-providers}
  (Wait-Control '编辑 Available' -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  Wait-Evidence '凭据仅本次运行有效'
  $null=Wait-Control ModelTag_0
  Press-Control CheckProvider
  Wait-Evidence '19 · 已同步至新会话'
  if($Screenshots){
   Save-LayoutShot saved-credential
   Set-DemoSize 480 720
   (Get-ScrollView ChannelScroll).SetScrollPercent(-1,100)
   Save-LayoutShot saved-credential-narrow
   Set-DemoSize 1360 790
  }
  # A replacement key must not inherit the previous key's validation status.
  (Get-Field Secret).SetValue($discoveryKey)
  if(Find-Control KeyStatus){throw 'Stale validation badge after changing the key'}
  Press-Control CheckProvider
  Wait-Evidence '19 · 保存渠道后可在新会话选择'
  $null=Wait-Control AddChannel
  (Get-Field ChannelName).SetValue('Updated')
  Press-Control MoreModels
  Select-ModelTag 'test-model-3'
  Press-Control AddChannel
  $null=Wait-Control '编辑 Updated' -ByName
  (Wait-Control '编辑 Updated' -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  if((Get-Field Model).Current.Value -ne 'test-model-3'){throw 'Edit was lost'}
  Wait-Evidence '凭据仅本次运行有效'
  Press-Control CheckProvider
  Wait-Evidence '19 · 已同步至新会话'
  (Get-Field Endpoint).SetValue("$base/restricted/v1")
  Press-Control CheckProvider
  Wait-Evidence '请填写 API 密钥'
  Press-Control CloseChannel
  Write-Output 'T08 save without query/default, first model lookup, reuse credentials, edit saved route, block reuse for changed URL'
  Write-Output 'T08 searchable providers, safe link import, keyless loopback, usage, quota, model selection and saved options'
 }finally{if(!$fixture.HasExited){$fixture.Kill();$null=$fixture.WaitForExit(3000)}}
}

function Test-ChannelEditor {
 Open-TestWindow -Local
 Press-Control Options; Press-Control Pref2
 $null=Wait-Control CLI
 if((Find-Control Channel) -or (Find-Control ReloadProviders)){throw 'Provider controls on Agents page'}
 if($Screenshots){
  . "$PSScriptRoot/test-layout.ps1"
  Set-DemoSize 1360 790
  Save-LayoutShot agents-light
  Press-Control Theme
  Save-LayoutShot agents-dark
 }
 Press-Control Pref4
 $null=Wait-Control 'CodeProxy · https://codeproxy.dev/v1' -ByName
 $null=Wait-Control 'Outman 官方渠道' -ByName
 if((Find-Control CLI) -or (Find-Control CodexLogin)){throw 'Agent controls on Providers page'}
 if((Wait-Control Provider_codeproxy).Current.HelpText -notmatch '统一接入 GPT 和 Claude 模型.*支持按量付费'){throw 'Missing provider summary or advantage'}
 if($Screenshots){
  Save-LayoutShot providers-dark
  foreach($theme in 'dark','light'){
   if($theme -eq 'light'){
    Press-Control Theme
    Save-LayoutShot providers-light
   }
   Press-Control Provider_codeproxy
   $option=Wait-Control SupportsClaude
   Save-LayoutShot "provider-protocols-$theme" $option
   Press-Control CloseChannel
   $null=Wait-Control Provider_codeproxy
  }
  Set-DemoSize 480 720
  Assert-WithinWindow Provider_codeproxy
  Save-LayoutShot providers-narrow
  Set-DemoSize 1360 790
 }
 Test-ProviderSetup
 # Same endpoint, independent custom and catalog configurations. No discovery or model calls.
 Press-Control NewChannel
 Assert-ProtocolSupport SupportsClaude 'On'
 Assert-ProtocolSupport SupportsCodex 'On'
 (Get-Field ChannelName).SetValue('Smoke')
 (Get-Field Endpoint).SetValue('https://codeproxy.dev/v1')
 (Get-Field Model).SetValue('custom-model')
 (Get-Field Secret).SetValue('sample-'+[guid]::NewGuid().ToString('N'))
 Press-Control AddChannel
 $null=Wait-Control '编辑 Smoke' -ByName
 Press-Control Done
 $picker=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 (Wait-Control '配置 CodeProxy…' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 $null=Wait-Control SupportsClaude
 if((Get-Field ChannelName).Current.Value -ne 'CodeProxy' -or (Get-Field Model).Current.Value){throw 'Custom channel incorrectly linked to official setup'}
 Press-Control CloseChannel
 Press-Control Provider_codeproxy
 $null=Wait-Control SupportsClaude
 Assert-ProtocolSupport SupportsClaude 'Off'
 Assert-ProtocolSupport SupportsCodex 'On'
 $null=Wait-Control ChannelLogo
 Press-Control UseCodexModel
 Wait-Evidence '未找到同地址'
 if((Get-Field Model).Current.Value){throw 'Local model imported from different provider'}
 Press-Control CloseChannel
 Press-Control Provider_codeproxy
 $null=Wait-Control SupportsClaude
 if($Screenshots){
  Save-LayoutShot provider-editor
  Press-Control Advanced
  (Get-ScrollView ChannelScroll).SetScrollPercent(-1,100)
  Save-LayoutShot provider-advanced
  Set-DemoSize 480 720
  Assert-WithinWindow CheckProvider
  Save-LayoutShot provider-advanced-narrow
  Set-DemoSize 1360 790
  Press-Control Advanced
 }
 (Get-Field Endpoint).SetValue('https://example.invalid/v1')
 for($i=0;$i -lt 20 -and (Find-Control ChannelLogo);$i++){Start-Sleep -Milliseconds 100}
 if(Find-Control ChannelLogo){throw 'CodeProxy logo remained after switching endpoints'}
 (Get-Field Endpoint).SetValue('https://codeproxy.dev/v1')
 $null=Wait-Control ChannelLogo
 Press-Control Pref2
 $null=Wait-Control CLI
 if(Find-Control SupportsClaude){throw 'Provider editor visible on Agents page'}
 Press-Control Pref4
 $null=Wait-Control SupportsClaude
 if((Get-Field ChannelName).Current.Value -ne 'CodeProxy' -or (Get-Field Endpoint).Current.Value -ne 'https://codeproxy.dev/v1'){throw 'Invalid catalog preset'}
 if(Find-Control ConfirmProtocol){throw 'Extra confirmation required'}
 (Get-Field Secret).SetValue('sample-'+[guid]::NewGuid().ToString('N'))
 Press-Control AddChannel
 Wait-Evidence '密钥仅在本次运行中可用'
 Press-Control Provider_codeproxy
 $null=Wait-Control '编辑服务商' -ByName
 Wait-Evidence '凭据仅本次运行有效'
 Wait-Evidence '✓ 本次有效'
 if((Get-Field ChannelName).Current.Value -ne 'CodeProxy'){throw 'Catalog did not reopen saved CodeProxy'}
 Press-Control CloseChannel
 Press-Control Done
 $picker=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 foreach($channel in 'Smoke','CodeProxy'){$null=Wait-Control $channel -ByName}
 if(Find-Control '配置 CodeProxy…' -ByName){throw 'Duplicate CodeProxy setup after save'}
 $picker.Collapse()
 Press-Control Options
 Press-Control Pref4
 Edit-SavedProvider Smoke
 Assert-ProtocolSupport SupportsClaude 'On'
 Assert-ProtocolSupport SupportsCodex 'On'
 if((Get-Field Model).Current.Value -ne 'custom-model'){throw 'Custom profile overwritten'}
 Wait-Evidence '凭据仅本次运行有效'
 Press-Control CloseChannel
 Press-Control Provider_codeproxy
 $null=Wait-Control '编辑服务商' -ByName
 Write-Output 'Official CodeProxy and custom Smoke coexist with separate credentials at the same URL'
 (Get-Field ChannelName).SetValue('My proxy')
 Press-Control AddChannel
 $null=Wait-Control '编辑 My proxy' -ByName
 Press-Control Provider_codeproxy
 Wait-Evidence '凭据仅本次运行有效'
 if((Get-Field ChannelName).Current.Value -ne 'My proxy'){throw 'Renamed catalog profile did not reopen'}
 if($Screenshots){Save-LayoutShot provider-reopen}
 Press-Control CloseChannel
 if($Screenshots){
  Press-Control Theme
  Save-LayoutShot saved-providers-dark
  Press-Control Theme
 }
 Write-Output 'T08 CodeProxy preset saves without confirmation, reopens the saved key and survives rename'
 $cards=foreach($group in 'official','partner','common','coding'){
  foreach($n in 1..3){
   @{id="$group-$n";name="$group $n";baseURL="https://example.invalid/$n";icon='AI';description='示例';badge='测试';category=$group;enabled=$true;sort=$n;version=1}
  }
 }
 $cards|ConvertTo-Json|Set-Content -Encoding utf8NoBOM "$dir/providers.v1.json"
 Press-Control ReloadProviders
 foreach($key in 'official-1','partner-1','common-1','coding-1'){$null=Wait-Control "Provider_$key"}
 $null=Wait-Control 'Outman 官方渠道' -ByName
 $null=Wait-Control '合作伙伴' -ByName
 if((Wait-Control Provider_partner-1).Current.HelpText -notmatch '示例.*测试'){throw 'Missing backend description or badge'}
 if($Screenshots){Save-LayoutShot provider-groups}
 if(Find-Control Provider_codeproxy){throw 'Removed provider still visible'}
 Press-Control Provider_coding-1
 $null=Wait-Control SupportsClaude
 if(Find-Control ChannelLogo){throw 'Unexpected logo for custom provider'}
 if((Get-Field ChannelName).Current.Value -ne 'coding 1'){throw 'Catalog refresh lost provider name'}
 Press-Control CancelChannel
 Press-Control NewChannel
 $null=Wait-Control ChannelName
 Assert-WithinWindow AddChannel
 $left=(Wait-Control ChannelName).Current.BoundingRectangle
 $right=(Wait-Control Model).Current.BoundingRectangle
 if($left.IntersectsWith($right)){throw 'Channel fields overlap'}
 Press-Control AddChannel; Wait-Evidence '请填写渠道名称'
 (Get-Field ChannelName).SetValue('本地开发')
 (Get-Field Model).SetValue('bad model')
 # TextChanged dismisses the previous error asynchronously. Let it finish
 # before submitting, or that handler can also dismiss the next error.
 for($i=0;$i -lt 40 -and (Find-Control ChannelIssue);$i++){Start-Sleep -Milliseconds 50}
 if((Find-Control ChannelIssue) -or (Get-Field ChannelName).Current.Value -ne '本地开发' -or
    (Get-Field Model).Current.Value -ne 'bad model'){throw 'Channel fields did not settle before validation'}
 Press-Control AddChannel; Wait-Evidence '请填写有效的模型 ID'
 (Get-Field Model).SetValue('example-model')
 (Get-Field Endpoint).SetValue('http://example.com')
 if((Get-Field Endpoint).Current.Value -ne 'http://example.com'){throw 'Endpoint input did not stick'}
 Press-Control AddChannel
 Wait-Evidence '请填写 HTTPS 地址'
 Press-Control Language; Wait-Evidence 'Use HTTPS without credentials'
 Press-Control Language
 (Get-Field Endpoint).SetValue('http://127.0.0.1:8111/')
 Press-Control AddChannel; Wait-Evidence '请填写 API 密钥'
 $marker='sample-'+[guid]::NewGuid().ToString('N')
 (Get-Field Secret).SetValue($marker)
 Press-Control AddChannel;Wait-Evidence '密钥仅在本次运行中可用'
 $null=Wait-Control '就绪' -ByName
 Edit-SavedProvider 本地开发
 if((Get-Field Endpoint).Current.Value -ne 'http://127.0.0.1:8111'){throw 'Saved address was not normalized'}
 (Get-Field Model).SetValue('edited-model')
 (Get-Field Secret).SetValue($marker)
 Stop-TestService
 Wait-Evidence '未保存的密钥和请求头值已清空'
 if((Find-Control AddChannel).Current.IsEnabled){throw 'Can save offline'}
 Press-Control Reconnect; $null=Wait-Control AddChannel
 if((Get-Field Model).Current.Value -ne 'edited-model'){throw 'Channel draft lost on reconnect'}
 Wait-Evidence '凭据仅本次运行有效'
 Press-Control AddChannel;Wait-Evidence '密钥仅在本次运行中可用'
 Edit-SavedProvider 本地开发
 if((Get-Field Model).Current.Value -ne 'edited-model'){throw 'Channel edit did not stick'}
 (Get-Field Secret).SetValue($marker)
 Press-Control AddChannel;Wait-Evidence '密钥仅在本次运行中可用'
 Press-Control NewChannel;(Wait-Control ChannelName).SetFocus();Press-Key 27
 $null=Wait-Control NewChannel
 Press-Control NewChannel
 if((Get-Field ChannelName).Current.Value){throw 'Cancelled form retained the name'}
 Press-Control CancelChannel;Close-TestWindow
 Open-TestWindow -Local;Press-Control Options;Press-Control Pref2
 if(Find-Control CodexAuthRefresh){
  $null=Wait-Control CodexLogin
  $null=Wait-Control CodexApiKeyLogin
  $null=Wait-Control CodexAuthStatus
 }
 Press-Control Pref4
 (Wait-Control '编辑 Updated' -ByName).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
 Wait-Evidence '未找到已保存的凭据'
 $null=Wait-Control ModelTag_0
 Press-Control CloseChannel
 Edit-SavedProvider 本地开发
 if((Get-Field Model).Current.Value -ne 'edited-model'){throw 'Channel edit lost on restart'}
 (Get-Field Model).SetValue('reopened-model')
 (Get-Field Secret).SetValue($marker)
 Press-Control AddChannel;Wait-Evidence '密钥仅在本次运行中可用'
 Edit-SavedProvider 本地开发
 if((Get-Field Model).Current.Value -ne 'reopened-model'){throw 'Could not update channel after restart'}
 # The window can exit before its private service releases SQLite.
 $child=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'" |
  Where-Object ExecutablePath -eq (Join-Path (Split-Path $Executable) 'service/node.exe')
 if(@($child).Count -ne 1){throw 'Expected one channel test service'}
 $serviceProcess=Get-Process -Id $child.ProcessId
 Close-TestWindow
 if(!$serviceProcess.WaitForExit(5000)){throw 'Channel service still running after window exit'}
 if(!(Test-Path -LiteralPath "$dir/workspace.sqlite" -PathType Leaf)){throw 'Channel database missing'}
 foreach($file in Get-ChildItem -LiteralPath $dir -File){
  $bytes=[IO.File]::ReadAllBytes($file.FullName)
  if([Text.Encoding]::UTF8.GetString($bytes).Contains($discoveryKey) -or [Text.Encoding]::Unicode.GetString($bytes).Contains($discoveryKey)){throw 'Discovery key was persisted'}
  if([Text.Encoding]::UTF8.GetString($bytes).Contains($privateValue) -or [Text.Encoding]::Unicode.GetString($bytes).Contains($privateValue)){throw 'Private header value was persisted'}
  if([Text.Encoding]::UTF8.GetString($bytes).Contains($marker) -or [Text.Encoding]::Unicode.GetString($bytes).Contains($marker)){
   throw "Sample key in $($file.Name)"
  }
 }
 Write-Output 'T08 local channel validation, save, edit, key rotation, cancel, disconnect and restart'
}

function Test-LocalLists {
 Open-TestWindow
 Press-Control Schedule
 Press-Control Preset0
 (Get-Field PlanName).SetValue('周报 🌱')
 (Get-Field PlanTime).SetValue('08:21')
 (Get-Field PlanGoal).SetValue("检查项目`r第二行")
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 Press-Control Market
 Press-Control SaveTemplate1
 Press-Control Saved
 $null=Wait-Control Template1
 Close-TestWindow
 $config=Get-Content "$dir/window.json" -Raw | ConvertFrom-Json
 $config.width=520
 $config.height=720
 $config.maximized=$false
 $config | ConvertTo-Json | Set-Content "$dir/window.json" -Encoding utf8
 Open-TestWindow -Compact
 if(!(Find-Control Schedule)){Press-Control Sidebar}
 Press-Control Schedule
 $null=Wait-Control '周一 1 份草稿' -ByName
 Assert-WithinWindow WeekDay6
 Press-Control EditPlan0
 if((Get-Field PlanName).Current.Value -ne '周报 🌱' -or (Get-Field PlanGoal).Current.Value -notmatch '(?s)检查项目\s+第二行' -or (Get-Field PlanTime).Current.Value -ne '08:21'){throw 'Draft fields lost on restart'}
 (Get-Field PlanTime).SetValue('12:34')
 $locked=[IO.File]::Open("$dir/drafts.json",'Open','Read','Read')
 try{
  Press-Control SavePlan
  Wait-Evidence '更改未保存'
  if((Get-Field PlanTime).Current.Value -ne '12:34'){throw 'Failed save lost input'}
 }finally{$locked.Dispose()}
 Press-Control SavePlan
 $null=Wait-Control EditPlan0
 if(!(Find-Control Market)){Press-Control Sidebar}
 Press-Control Market
 Assert-WithinWindow Saved
 Press-Control Saved
 $null=Wait-Control Template1
 if(Find-Control Template0){throw 'Unexpected favorite after reopening'}
 $box=Wait-Control MarketSearch
 (Get-Field MarketSearch).SetValue('测试设计')
 Wait-Evidence '模板\s+1'
 # Focus can move when the compact drawer finishes closing. Only retry opening a preview.
 for($attempt=0;$attempt -lt 3 -and !(Find-Control ApplyTemplate);$attempt++){
  $box.SetFocus()
  for($i=0;$i -lt 15 -and !$box.Current.HasKeyboardFocus;$i++){Start-Sleep -Milliseconds 100}
  if(!$box.Current.HasKeyboardFocus){continue}
  Press-Key 13
  Start-Sleep -Milliseconds 250
 }
 $null=Wait-Control ApplyTemplate
 Press-Key 27
 if(Find-Control ApplyTemplate){throw 'Template still open after Esc'}
 Press-Control SaveTemplate1
 Wait-Evidence '暂无收藏的模板'
 Close-TestWindow
 Open-TestWindow -Compact
 if(!(Find-Control Market)){Press-Control Sidebar}
 Press-Control Market
 Press-Control Saved
 Wait-Evidence '暂无收藏的模板'
 if(!(Find-Control Schedule)){Press-Control Sidebar}
 Press-Control Schedule
 Press-Control EditPlan0
 if((Get-Field PlanTime).Current.Value -ne '12:34'){throw 'Draft update lost'}
 Press-Control CancelPlan
 Press-Control RemovePlan0
 Press-Control PrimaryButton
 $null=Wait-Control EmptyPlan
 Close-TestWindow
 $future='{"version":42,"items":[]}'
 [IO.File]::WriteAllText("$dir/favorites.json",$future)
 Open-TestWindow -Compact
 if(!(Find-Control Schedule)){Press-Control Sidebar}
 Press-Control Schedule
 $null=Wait-Control EmptyPlan
 if(!(Find-Control Market)){Press-Control Sidebar}
 Press-Control Market
 Wait-Evidence '已保留原文件'
 Press-Control SaveTemplate0
 Press-Control Saved
 Wait-Evidence '暂无收藏的模板'
 Close-TestWindow
 if([IO.File]::ReadAllText("$dir/favorites.json") -ne $future){throw 'Overwrote unknown favorites format'}
 Write-Output 'T17 local drafts, failed save and retry, favorites, restart, narrow layout, Enter and Esc, unknown version protected'
}

function Test-EventStream {
 . "$PSScriptRoot/test-layout.ps1"
 # Only the disposable copy can delay a rejected send or close an individual SSE response.
 $copy=Join-Path $dir 'client'
 $null=New-Item -ItemType Directory -Path $copy -Force
 Get-ChildItem -LiteralPath (Split-Path $Executable) -Exclude '*.obj' |
  Copy-Item -Destination $copy -Recurse
 $script:Executable=Join-Path $copy (Split-Path -Leaf $Executable)
 Add-Content -LiteralPath "$copy/service/boot.mjs" -Value @'

import { existsSync, unlinkSync, writeFileSync } from "node:fs";
const signal = new URL("./end-stream", import.meta.url);
const rejectSend = new URL("./reject-send", import.meta.url);
const sendWaiting = new URL("./send-waiting", import.meta.url);
const releaseSend = new URL("./release-send", import.meta.url);
listener = (req, res) => {
  if (req.method !== "POST" || !/^\/api\/v1\/tasks\/[^/]+\/runs$/.test(req.url) || !existsSync(rejectSend))
    return handle(req, res);
  unlinkSync(rejectSend);
  req.resume();
  writeFileSync(sendWaiting, "");
  const timer = setInterval(() => {
    if (!existsSync(releaseSend)) return;
    unlinkSync(releaseSend);
    res.writeHead(409, { "content-type": "application/json" }).end(JSON.stringify({ code: "STALE_VERSION" }));
  }, 40);
  res.on("close", () => clearInterval(timer));
};
server.on("request", (req, res) => {
  if (!req.url.startsWith("/api/v1/events?")) return;
  const timer = setInterval(() => {
    if (!existsSync(signal) || !res.headersSent) return;
    unlinkSync(signal);
    res.end();
  }, 80);
  res.on("close", () => clearInterval(timer));
});
'@
 Open-TestWindow
 Set-DemoSize 1300 760
 (Get-Field Goal).SetValue('断流验证 · 开发任务')
 Press-Control Start;Wait-Evidence 'exit 1';$null=Wait-Control Repair
 Press-Control Split
 Press-Control New
 $menu=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $menu.Expand()
 (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($menu.Current.ExpandCollapseState -ne 'Collapsed'){$menu.Collapse()}
 (Get-Field Goal).SetValue('断流验证 · 文案任务')
 Press-Control Start
 $null=Wait-Control Allow
 Press-Control SwitchPane
 $null=Wait-Control OtherAllow
 (Get-Field Goal).SetValue('断流期间保留草稿')
 $null=New-Item -ItemType File -Path "$copy/service/reject-send"
 Press-Control Send
 for($attempt=0;$attempt -lt 60 -and !(Test-Path "$copy/service/send-waiting");$attempt++){
  Start-Sleep -Milliseconds 50
 }
 if(!(Test-Path "$copy/service/send-waiting")){throw 'The fixture did not receive the send request'}
 Press-Control SwitchPane
 $null=Wait-Control Allow
 $null=New-Item -ItemType File -Path "$copy/service/release-send"
 for($attempt=0;$attempt -lt 60 -and (Test-Path "$copy/service/release-send");$attempt++){
  Start-Sleep -Milliseconds 50
 }
 if(Test-Path "$copy/service/release-send"){throw 'The rejection response was not released'}
 $null=Wait-Control '就绪' -ByName
 if((Find-Control DraftSendError) -or (Find-Control DismissError)){throw 'Send error appeared on the other task'}
 Press-Control SwitchPane
 $null=Wait-Control OtherAllow
 $failure=(Wait-Control DraftSendError).Current.Name
 if($failure -notmatch '发送失败.*任务状态已变化'){throw "Wrong send error: $failure"}
 Assert-Goal '^断流期间保留草稿$'
 Press-Control SwitchPane
 $null=Wait-Control Allow
 if((Find-Control DraftSendError) -or (Find-Control DismissError)){throw 'Send error appeared on the other task'}
 Press-Control SwitchPane
 $null=Wait-Control DraftSendError
 Write-Output 'Delayed send rejection belongs to its original draft across pane switches'
 $service=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'"
 if(@($service).Count -ne 1){throw 'Missing test service'}
 $null=New-Item -ItemType File -Path "$copy/service/end-stream"
 Wait-Evidence '会话同步已暂停'
 if((Find-Control Send).Current.IsEnabled){throw 'Send enabled while paused'}
 Press-Control Reconnect; $null=Wait-Control Repair
 Assert-Goal '断流期间保留草稿'
 $null=Wait-Control OtherAllow
 $null=Wait-Control DraftSendError
 Press-Control OtherDeny
 Press-Control PrimaryButton
 for($attempt=0;$attempt -lt 60 -and (Find-Control OtherDeny);$attempt++){
  Start-Sleep -Milliseconds 50
 }
 if(Find-Control OtherDeny){throw 'The restored approval did not resolve'}
 Press-Control Repair;Wait-Evidence '(?s)exit 1.*exit 0';Wait-Evidence '检查通过'
 $after=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'"
 if(@($after).Count -ne 1 -or $after.ProcessId -ne $service.ProcessId -or $after.CreationDate -ne $service.CreationDate){throw 'Replaced a live service on stream reconnect'}
 if(@(Get-ChildItem "$dir/evidence" -File).Count -ne 2){throw 'Extra check after reconnect'}
 Write-Output 'T16 T21 SSE-only disconnect, same process, draft preserved, repair delivered exactly two checks'
}
