function Test-LongApproval {
 . "$PSScriptRoot/test-layout.ps1"
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  # Replace only the demo summary in the private test copy. The demo still writes only messages.md.
  $copy=Join-Path $dir 'client'
  $null=New-Item -ItemType Directory -Path $copy -Force
  Get-ChildItem -LiteralPath (Split-Path $Executable) -Exclude '*.obj' | Copy-Item -Destination $copy -Recurse
  $script:Executable=Join-Path $copy (Split-Path -Leaf $Executable)
  $worker=Join-Path $copy 'service/packages/storage/src/worker.ts'
  $source=[IO.File]::ReadAllText($worker)
  $original='"写入 messages.md / Write bilingual copy"'
  if(!$source.Contains($original)){throw 'Missing demo approval fixture'}
  $summary=@{tool='Bash';input=@{command=("echo 仅供核对审批显示`n"*88)+'echo END_审批末行'}} | ConvertTo-Json -Compress
  [IO.File]::WriteAllText($worker,$source.Replace($original,($summary|ConvertTo-Json -Compress)))
  function Expand-Command([string]$id){
   $item=Wait-Control $id
   $pattern=$item.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
   if($pattern.Current.ExpandCollapseState -ne 'Collapsed'){throw "$id expanded by default"}
   $pattern.Expand()
   Start-Sleep -Milliseconds 500
   $view=$item.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::IsScrollPatternAvailableProperty,$true))
   if(!$view){throw "$id has no scroll viewer"}
   $scroll=$view.GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
   if(!$scroll.Current.VerticallyScrollable){throw "$id cannot scroll"}
   $scroll.SetScrollPercent(-1,100)
   Start-Sleep -Milliseconds 380
   if($scroll.Current.VerticalScrollPercent -lt 98){throw "$id cannot reach the last line"}
   Wait-Evidence 'END_审批末行'
   Write-Output "$id collapsed on entry, expanded and scrolled to the end"
  }
  Open-TestWindow
  Set-DemoSize 1440 810
  $menu=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $menu.Expand()
  (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($menu.Current.ExpandCollapseState -ne 'Collapsed'){$menu.Collapse()}
  (Get-Field Goal).SetValue('长命令审批验证')
  Press-Control Start
  $null=Wait-Control Allow
  Press-Control Split
  Press-Control New
  $menu=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $menu.Expand()
  (Wait-Control 'A · 计费' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($menu.Current.ExpandCollapseState -ne 'Collapsed'){$menu.Collapse()}
  (Get-Field Goal).SetValue('并排对照')
  Press-Control Start
  $null=Wait-Control Repair
  Expand-Command OtherApprovalCommand
  foreach($id in 'OtherAllow','OtherDeny','OtherStop'){Assert-WithinWindow $id}
  Press-Control OtherAllow
  Wait-Evidence '剩余时间'
  Expand-Command ConfirmApprovalCommand
  Assert-WithinWindow PrimaryButton
  Assert-WithinWindow CloseButton
  Press-Control CloseButton
  $null=Wait-Control OtherAllow
  Set-DemoSize 480 420
  Press-Control CompactSwitch
  $null=Wait-Control Allow
  Expand-Command ApprovalCommand
  foreach($id in 'Allow','Deny','Stop'){
   (Wait-Control $id).SetFocus()
   Assert-DemoFocus $id
   Assert-WithinWindow $id
  }
  Press-Control Allow
  Wait-Evidence '剩余时间'
  Expand-Command ConfirmApprovalCommand
  Assert-WithinWindow PrimaryButton
  Assert-WithinWindow CloseButton
  Press-Control CloseButton
  Press-Control Deny
  Wait-Evidence '已拒绝'
  Set-DemoSize 1440 810
  if(!(Find-Control Diff)){Press-Control Inspector}
  $null=Wait-Control Accept
  Press-Control Diff
  Wait-Evidence '工作目录没有变更'
  if(Get-ChildItem "$dir/worktrees" -Filter messages.md -File -Recurse){throw 'Denied action wrote a file'}
  Write-Output 'Long approval details, side and compact controls, cancellation and rejection passed'
  Close-TestWindow
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}

function Test-ParallelTasks {
 . "$PSScriptRoot/test-layout.ps1"
 $old=[DemoLayout]::SetThreadDpiAwarenessContext(-4)
 try{
  $priorMarker=$env:AW_TEST_SECRET
  try{
   $env:AW_TEST_SECRET='test-only'
   Open-TestWindow
  }finally{$env:AW_TEST_SECRET=$priorMarker}
  Set-DemoSize 1440 810
  function Select-DemoMode([string]$name){
   $menu=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
   $menu.Expand()
   (Wait-Control $name -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
   if($menu.Current.ExpandCollapseState -ne 'Collapsed'){$menu.Collapse()}
  }
  function Send-TerminalLine([string]$command){
   (Get-Field Line).SetValue($command)
   (Wait-Control Line).SetFocus()
   Press-Key 13
  }
  Select-DemoMode 'B · 文案'
  $copyGoal='并排文案 · 校对新用户欢迎页的中英文提示，统一产品名称和操作用语，整理为一份可供发布前审核的文档。'
  $notes=@('欢迎回来','开始新对话','打开项目','查看最近任务','继续上次编辑','创建工作目录','查看更改','等待确认','保留草稿','取消操作')
  (Get-Field Goal).SetValue($copyGoal+((1..80 | ForEach-Object {"`n校对段落 $_ · "+$notes[($_-1)%10]}) -join ''))
  Press-Control Start
  $null=Wait-Control Allow
  Press-Control Split
  if((Wait-Control SplitTarget).Current.Name -notmatch '已固定'){throw 'No instruction for picking the second task'}
  Press-Control Console
  Send-TerminalLine 'echo copy>copy.scope'
  (Get-Field Line).SetValue('copy-unsent')
  Press-Control New
  Select-DemoMode 'A · 计费'
  (Get-Field Goal).SetValue('并排计费 · 修复普通渠道漏算输出费用的问题，保留固定价格渠道的计费规则，并为这两种情况分别添加单元测试。'+("`n核算明细"*80))
  Press-Control Start
  $null=Wait-Control Repair
  Assert-WithinWindow SwitchPane
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排文案.*等待审批' -or (Find-Control Allow)){throw 'Approval crossed panes'}
  (Get-Field Goal).SetValue('计费草稿')
  if((Wait-Control SplitTarget).Current.Name -notmatch '^发送给 · 并排计费'){throw 'Wrong send target'}
  if((Wait-Control OtherApprovalLabel).Current.Name -notmatch 'messages.md'){throw 'Missing approval summary'}
  Assert-WithinWindow OtherStop
  Save-LayoutShot parallel-approval
  Set-DemoSize 480 560
  if((Wait-Control CompactPeer).Current.Name -notmatch '待审批.*并排文案'){throw 'Pending approval not indicated in compact mode'}
  Assert-WithinWindow CompactSwitch
  Press-Control CompactSwitch
  Assert-Goal '^$'
  $null=Wait-Control Allow
  Assert-WithinWindow Allow
  Assert-WithinWindow Deny
  Assert-WithinWindow Stop
  Press-Control CompactSwitch
  Assert-Goal '^计费草稿$'
  Set-DemoSize 1440 810
  Assert-WithinWindow OtherAllow
  Write-Output 'Pending side approval reachable through compact switch and preserved on return'
  Press-Control OtherAllow
  Wait-Evidence '剩余时间'
  Press-Control CloseButton
  Start-Sleep -Milliseconds 450
  $null=Wait-Control OtherDeny
  function Recent-TaskIds {
   $entries=(Wait-Control Tasks).FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)
   $rows=@($entries | Where-Object {$_.Current.Name -match '^并排(文案|计费)'})
   if($rows.Count -lt 2){throw 'Recent task rows unavailable'}
   ($rows | ForEach-Object {$_.GetRuntimeId() -join '.'}) -join '/'
  }
  $rowIds=Recent-TaskIds
  Press-Control OtherDeny
  if((Wait-Control PrimaryButton).Current.Name -ne '确认拒绝' -or (Find-Control SecondaryButton)){throw 'Ambiguous denial dialog'}
  Press-Control PrimaryButton
  for($i=0;$i -lt 80 -and (Find-Control OtherDeny);$i++){Start-Sleep -Milliseconds 100}
  if(Find-Control OtherDeny){throw 'Side-pane denial did not resolve its own request'}
  if((Recent-TaskIds) -ne $rowIds){throw 'Recent rows rebuilt on approval'}
  Write-Output 'Side-pane denial resolved the pinned task while preserving the main task and draft'
  Assert-Goal '^计费草稿$'
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排文案'){throw 'Main task changed after side-pane denial'}
  Press-Control Console
  if((Get-Field Line).Current.Value){throw 'Leaked terminal draft into the main task'}
  $probe=Join-Path (Split-Path $Executable) 'NativeTests.exe'
  if(!(Test-Path -LiteralPath $probe)){$probe=(Resolve-Path "$root/apps/windows/x64/$Configuration/NativeTests.exe").Path}
  Send-TerminalLine 'chcp 65001 >nul'
  Send-TerminalLine ('"'+$probe+'" --interactive-probe')
  $first=(Wait-Control LogView).Current.ItemStatus
  if($first -notmatch '^\d+x\d+$'){throw "Missing terminal size $first"}
  Start-Sleep -Milliseconds 800
  Wait-Evidence "PTY=$first"
  Send-TerminalLine '中文交互'
  Wait-Evidence '收到=中文交互'
  Set-DemoSize 1200 690
  $second=(Wait-Control LogView).Current.ItemStatus
  if(!$second -or $first -eq $second){throw "Terminal size unchanged $first"}
  Send-TerminalLine 'resize'
  Start-Sleep -Milliseconds 400
  Wait-Evidence "PTY=$second"
  (Wait-Control Line).SetFocus()
  Press-DemoCtrl 67
  Wait-Evidence 'INT_CONFIRMED'
  Write-Output "T07 real console reported $first -> $second, Chinese input and Ctrl+C acknowledged"
  Set-DemoSize 1440 810
  (Get-Field Line).SetValue('billing-unsent')
  Assert-Scroll Flow $true
  Assert-Scroll OtherFlow $true
  (Get-ScrollView Flow).SetScrollPercent(-1,0)
  (Get-ScrollView OtherFlow).SetScrollPercent(-1,0)
  $null=Wait-Control Latest
  Assert-Scroll OtherFlow $false
  Press-Control SwitchPane
  Assert-Goal '^$'
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排计费'){throw 'Wrong peer after denial'}
  Assert-Scroll Flow $true
  Assert-Scroll OtherFlow $true
  if((Wait-Control OtherLog).Current.Name -match '校对段落'){throw 'Mixed preview'}
  Press-Control Console
  if((Get-Field Line).Current.Value -ne 'copy-unsent'){throw 'Missing copy draft'}
  if((Wait-Control Details).Current.Name -match 'INT_CONFIRMED'){throw 'Mixed terminal output'}
  Send-TerminalLine 'if exist copy.scope if not exist billing.mjs echo COPY_OK'
  Wait-Evidence 'COPY_OK'
  Press-Control Checks
  $null=Wait-Control Accept
  if((Find-Control Allow) -or (Wait-Control SwitchPane).Current.Name -notmatch '并排计费'){
   throw 'Side-pane denial changed the wrong task or left a pending approval'
  }
  Press-Control SwitchPane
  $null=Wait-Control Repair
  Assert-Goal '^计费草稿$'
  $null=Wait-Control Latest
  Assert-Scroll Flow $false
  Assert-Scroll OtherFlow $false
  if((Wait-Control OtherLog).Current.Name -match '核算明细'){throw 'Mixed preview after switching'}
  Press-Control Latest
  Assert-Scroll Flow $true
  Assert-Scroll OtherFlow $false
  Write-Output 'T07 independent transcript and preview scroll positions restored'
  Press-Control Console
  if((Get-Field Line).Current.Value -ne 'billing-unsent'){throw 'Missing second task terminal draft'}
  Wait-Evidence 'INT_CONFIRMED'
  $trees=Get-ChildItem -LiteralPath "$dir/worktrees" -Directory
  if($trees.Count -ne 2 -or @($trees|Where-Object {Test-Path (Join-Path $_.FullName 'copy.scope')}).Count -ne 1){throw 'Incorrect worktree writes'}
  foreach($tree in $trees){
   if(Test-Path (Join-Path $tree.FullName 'messages.md')){throw 'Denied file was written'}
  }
  Write-Output 'T07 two live shells, separate drafts, file ownership, approval and focus switching passed'
  Press-Control SwitchShell
  Wait-Evidence '将结束当前任务的终端'
  Press-Control CloseButton
  Start-Sleep -Milliseconds 500
  if((Get-Field Line).Current.Value -ne 'billing-unsent' -or (Wait-Control Details).Current.Name -notmatch 'INT_CONFIRMED'){throw 'Cancelled switch lost terminal state'}
  Press-Control SwitchShell
  Press-Control PrimaryButton
  Wait-Evidence '切换到 cmd'
  if((Get-Field Line).Current.Value -ne 'billing-unsent' -or (Wait-Control Details).Current.Name -match 'INT_CONFIRMED'){throw 'Replaced shell lost draft or inherited old output'}
  Send-TerminalLine 'if ((Test-Path .\billing.mjs) -and !$env:AW_TEST_SECRET) { Write-Host ("PS_OK_"+(7*6)) -ForegroundColor Green }'
  Wait-Evidence 'PS_OK_42'
  if($Screenshots){
   # Sample only the isolated window's terminal output. Do not persist any pixels.
   Start-Sleep -Milliseconds 450
   $frame=$window.Current.BoundingRectangle
   $view=(Wait-Control LogView).Current.BoundingRectangle
   $bitmap=[Drawing.Bitmap]::new([int]$frame.Width,[int]$frame.Height)
   try{
    $g=[Drawing.Graphics]::FromImage($bitmap)
    $dc=$g.GetHdc()
    try{if(![DemoLayout]::PrintWindow($proc.MainWindowHandle,$dc,2)){throw 'Terminal capture failed'}}finally{$g.ReleaseHdc($dc);$g.Dispose()}
    $green=0
    for($y=[int]($view.Top-$frame.Top);$y -lt [int]($view.Bottom-$frame.Top);$y++){
     for($x=[int]($view.Left-$frame.Left);$x -lt [int]($view.Right-$frame.Left);$x++){
      $c=$bitmap.GetPixel($x,$y)
      if($c.G -gt $c.R+45 -and $c.G -gt $c.B+35){$green++}
     }
    }
    if($green -lt 20){throw "PowerShell green text was not rendered ($green pixels)"}
    Write-Output "T07 rendered PowerShell color in terminal viewport ($green green pixels)"
   }finally{$bitmap.Dispose()}
  }
  Send-TerminalLine "Write-Host ('GO_'+(1+2))`rWrite-Host ('DONE_'+(2+3))"
  $confirmation=[TestPicker]::Find($proc.MainWindowHandle)
  if(!$confirmation -or ![TestPicker]::Choose($confirmation,7)){throw 'Missing multiline cancellation'}
  Start-Sleep -Milliseconds 400
  if((Get-Field Line).Current.Value -notmatch 'DONE_' -or (Wait-Control Details).Current.Name -match 'GO_3|DONE_5'){throw 'Cancelled multiline executed or lost draft'}
  (Wait-Control Line).SetFocus()
  Press-Key 13
  $confirmation=[TestPicker]::Find($proc.MainWindowHandle)
  if(!$confirmation -or ![TestPicker]::Choose($confirmation,6)){throw 'Missing multiline confirmation'}
  Wait-Evidence 'GO_3'
  Wait-Evidence 'DONE_5'
  Press-Control SwitchShell
  Press-Control PrimaryButton
  Wait-Evidence '切换到 PowerShell'
  Send-TerminalLine 'set /a 17*19'
  Wait-Evidence '323'
  Write-Output 'T07 confirmed shell switch, PowerShell in worktree, multiline cancel/accept, return to cmd passed'
  Press-Control Checks
  if((Wait-Control ReviewTurn1).Current.Name -notmatch '^并排计费'){throw 'Wrong billing report'}
  Press-Control ReviewTurn1
  Assert-Goal '^计费草稿$'
  function Start-CopyFollowup([string]$message){
   Press-Control SwitchPane
   Assert-Goal '^$'
   if((Wait-Control SplitTarget).Current.Name -notmatch '^发送给 · 并排文案'){throw 'Wrong follow-up target'}
   (Get-Field Goal).SetValue($message)
   (Wait-Control Goal).SetFocus()
   if(![DemoLayout]::ShiftEnter($proc.MainWindowHandle,$proc.Id)){throw 'Cannot send follow-up'}
   $null=Wait-Control Allow
   Assert-Goal '^$'
   Press-Control SwitchPane
   $null=Wait-Control OtherAllow
   Assert-Goal '^计费草稿$'
   if((Find-Control Allow) -or (Wait-Control ReviewTurn1).Current.Name -notmatch '^并排计费'){throw 'Main task changed'}
  }
  Start-CopyFollowup '文案第二轮，停止本次写入'
  Press-Control OtherStop
  Wait-Evidence '并排文案[^\r\n]*已取消'
  Assert-Goal '^计费草稿$'
  if((Find-Control OtherAllow) -or (Find-Control OtherStop)){throw 'Stopped task still actionable'}
  foreach($tree in $trees){
   if(Test-Path (Join-Path $tree.FullName 'messages.md')){throw 'Stopped task wrote file'}
  }
  Start-CopyFollowup '文案第三轮，允许写入'
  Press-Control OtherAllow
  Wait-Evidence '副栏任务 · '
  if((Wait-Control PrimaryButton).Current.Name -ne '允许一次'){throw 'Unexpected confirmation'}
  Press-Control PrimaryButton
  Wait-Evidence '并排文案[^\r\n]*待验收'
  Assert-Goal '^计费草稿$'
  $null=Wait-Control Repair
  foreach($tree in $trees){
   if((Test-Path (Join-Path $tree.FullName 'messages.md')) -ne (Test-Path (Join-Path $tree.FullName 'copy.scope'))){throw 'Approval wrote to wrong task'}
  }
  Press-Control SwitchPane
  $null=Wait-Control Accept
  if((Wait-Control ReviewTurn1).Current.Name -notmatch '^并排文案'){throw 'Wrong copy report'}
  # The interrupted second run never reached review.
  if((Wait-Control ReviewTurn2).Current.Name -ne '文案第三轮，允许写入'){throw 'Follow-up attached to wrong report'}
  Press-Control ReviewTurn2
  Assert-Goal '^$'
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排计费'){throw 'Review switched the peer'}
  Write-Output 'T07 Shift+Enter, side approval cancellation, stop, allow, scoped file write and review targets passed'
  Press-Control Console
  $stressPayload='x'*80
  $stressCommand="for /L %i in (1,1,1500) do @echo stream-load-%i-$stressPayload"
  $stressCpu=$proc.CPU
  $stressPeak=$proc.WorkingSet64
  $stressClock=[Diagnostics.Stopwatch]::StartNew()
  Send-TerminalLine $stressCommand
  $stressDone=$false
  for($attempt=0;$attempt -lt 600;$attempt++){
   $proc.Refresh()
   if($proc.HasExited){throw "Window exited during terminal load $($proc.ExitCode)"}
   $stressPeak=[math]::Max($stressPeak,$proc.WorkingSet64)
   $names=$window.FindAll([Windows.Automation.TreeScope]::Descendants,
    [Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name}
   if(($names -join ' ') -match 'stream-load-1500-'){$stressDone=$true;break}
   Start-Sleep -Milliseconds 100
  }
  if(!$stressDone){throw '1,500-line terminal stress did not reach its final marker'}
  $stressMs=$stressClock.Elapsed.TotalMilliseconds
  if(!(Wait-Control PaneNote).Current.Name.Contains('64,000')){throw 'Terminal log did not report its 64,000-character history limit'}
  Write-Output "T07 stream sample 1,500 lines, $([math]::Round($stressMs))ms, $([math]::Round(1500/($stressMs/1000),1)) lines/s, app CPU $([math]::Round($proc.CPU-$stressCpu,2))s, peak working set $([math]::Round($stressPeak/1MB,1))MB"
  foreach($nav in 'Overview','Inbox','Schedule','Market','Overview'){
   Press-Control $nav
   Start-Sleep -Milliseconds 350
   if((Recent-TaskIds) -ne $rowIds){throw "Recent rows rebuilt on $nav"}
  }
  Write-Output 'Recent task UI elements retained across approvals, streaming, pane changes and five menu selections'
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}
