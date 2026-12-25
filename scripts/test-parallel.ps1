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
  (Get-Field Goal).SetValue('并排文案'+('校对'*25)+("`n校对段落"*80))
  Press-Control Start
  $null=Wait-Control Allow
  Press-Control Split
  Press-Control Console
  Send-TerminalLine 'echo copy>copy.scope'
  (Get-Field Line).SetValue('copy-unsent')
  Press-Control New
  Select-DemoMode 'A · 计费'
  (Get-Field Goal).SetValue('并排计费'+('核算'*25)+("`n核算明细"*80))
  Press-Control Start
  $null=Wait-Control Repair
  Assert-WithinWindow SwitchPane
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排文案.*等待审批' -or (Find-Control Allow)){throw 'Approval crossed panes'}
  (Get-Field Goal).SetValue('计费草稿')
  Press-Control Console
  if((Get-Field Line).Current.Value){throw 'Leaked terminal draft'}
  $probe=(Resolve-Path "$root/apps/windows/x64/$Configuration/NativeTests.exe").Path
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
  $null=Wait-Control Allow
  Assert-Goal '^$'
  if((Wait-Control SwitchPane).Current.Name -notmatch '并排计费'){throw 'Wrong peer'}
  Assert-Scroll Flow $true
  Assert-Scroll OtherFlow $true
  if((Wait-Control OtherLog).Current.Name -match '校对段落'){throw 'Mixed preview'}
  Press-Control Console
  if((Get-Field Line).Current.Value -ne 'copy-unsent'){throw 'Missing copy draft'}
  if((Wait-Control Details).Current.Name -match 'INT_CONFIRMED'){throw 'Mixed terminal output'}
  Send-TerminalLine 'if exist copy.scope if not exist billing.mjs echo COPY_OK'
  Wait-Evidence 'COPY_OK'
  Press-Control Checks
  Press-Control Deny
  $null=Wait-Control Accept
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
  if((Get-Field Line).Current.Value -ne 'billing-unsent'){throw 'Missing billing draft'}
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
 }finally{$null=[DemoLayout]::SetThreadDpiAwarenessContext($old)}
}
