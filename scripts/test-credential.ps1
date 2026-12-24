# Opt-in smoke test with an empty repository. Only the native broker handles real keys.
function Read-SmokeState {
 $result = & node "$root/tests/fixtures/codex-smoke.mjs" $testId state $profileType
 if($LASTEXITCODE){throw 'Cannot verify disposable workspace'}
 $result|ConvertFrom-Json
}
function Wait-SmokeTurn([int]$count){
 for($i=0;$i -lt 150;$i++){
  if($proc.HasExited){throw 'Test window closed'}
  $result=Read-SmokeState
  if($result.count -gt $count){throw 'Unexpected additional turn'}
  if($result.count -eq $count -and $result.status -notin 'queued','running','verifying'){return $result}
  Start-Sleep -Milliseconds 750
 }
 throw 'Timed out waiting for Codex'
}
function Answer-SmokePrompt([bool]$allow){
 # Only respond to our test process, expected task, origin and model. No tool approval.
 $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ClassNameProperty,'#32770')
 $state=Read-SmokeState
 for($i=0;$i -lt 75;$i++){
  if(!$state.task){$state=Read-SmokeState}
  foreach($d in $window.FindAll([Windows.Automation.TreeScope]::Descendants,$filter)){
   if($d.Current.ProcessId -ne $proc.Id){continue}
   if($d.Current.ClassName -ne '#32770' -or $d.Current.Name -ne 'Outman' -or !$state.task){continue}
   $label="仅本次允许 codex 使用该渠道的凭据？" + [char]10 + "gpt-6.3-astra" + [char]10 + $base + [char]10 + "Task: " + $state.task
   $names=$d.FindAll([Windows.Automation.TreeScope]::Children,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name.Replace([string][char]13,'')}
   if($names -cnotcontains $label){continue}
   $button=if($allow){6}else{7}
   if(![TestPicker]::Choose([IntPtr]$d.Current.NativeWindowHandle,$button)){throw 'No credential decision button'}
   return
  }
  Start-Sleep -Milliseconds 200
 }
 throw 'Expected a per-turn credential prompt for the exact model and test task'
}
function Test-CredentialFlow {
 $smokeProfile=if($AllowPaidCodeProxy){Join-Path ([IO.Path]::GetTempPath()) "Outman-smoke-$testId"}else{$dir}
 if(Test-Path -LiteralPath $smokeProfile){throw 'Profile already exists'}
 $server=$null
 try{
  if($AllowPaidCodeProxy){
   $base='https://codeproxy.dev/v1'
   $source=$profileType='paid-codeproxy'
  }else{
   $profileType='loopback'
   $si=[Diagnostics.ProcessStartInfo]::new((Get-Command node.exe).Source)
   $si.ArgumentList.Add("$root/tests/fixtures/codex-smoke-loopback.mjs")
   $si.CreateNoWindow=$true
   $si.UseShellExecute=$false
   $si.RedirectStandardInput=$true
   $si.RedirectStandardOutput=$true
   $server=[Diagnostics.Process]::Start($si)
   $sample=$server.StandardOutput.ReadLine()|ConvertFrom-Json
   $source=$base=$sample.base
   if($base -notmatch '^http://127\.0\.0\.1:\d+/v1$'){throw 'Invalid loopback fixture'}
  }
  node "$root/tests/fixtures/codex-smoke.mjs" $testId prepare $source
  if($LASTEXITCODE){throw 'Test workspace setup failed'}
  Open-TestWindow -Local
  Press-Control Options
  Press-Control Pref4
  Edit-SavedProvider Smoke
  if(!$AllowPaidCodeProxy){
   (Get-Field Secret).SetValue($sample.marker)
   Press-Control AddChannel
   Wait-Evidence '密钥仅在本次运行中可用'
  }else{
   Wait-Evidence '已保存在 Windows 凭据管理器'
   Press-Control CloseChannel
   Press-Control Done
   Close-TestWindow
   Open-TestWindow -Local
   Press-Control Options
   Press-Control Pref4
   Edit-SavedProvider Smoke
   Wait-Evidence '已保存在 Windows 凭据管理器'
   Write-Output 'Saved channel verified across two Outman processes'
   Press-Control CloseChannel
  }
  Press-Control Done
  Press-Control New
  $picker=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $picker.Expand()
  (Wait-Control Smoke -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
  if((Get-Field ComposerModel).Current.Value -cne 'gpt-6.3-astra'){throw 'Model mismatch'}
  $null=Wait-Control '权限模式 · 工作区访问' -ByName
  $null=Wait-Control '思考强度 · 自动' -ByName
  $marker='OUTMAN-'+$testId.Substring(0,8)
  $first="In this empty test worktree use apply_patch once to create outman-smoke.txt with the single line $marker. No other actions, no subagents. Reply only OK."
  (Get-Field Goal).SetValue($first)
  Press-Control Start
  Answer-SmokePrompt $false
  $denied=Wait-SmokeTurn 1
  if($denied.error -ne 'CREDENTIAL_DENIED' -or $denied.written -or $denied.usage[0]){throw 'Denial did not stop the turn'}
  if($server){
   $server.StandardInput.WriteLine('count')
   if($server.StandardOutput.ReadLine() -ne '0'){throw 'Denied request reached loopback'}
  }
  Write-Output 'Declining access stopped the request before model use'
  $null=Wait-Control RetryWithModel
  (Get-Field Goal).SetValue($first)
  Press-Control Send
  Answer-SmokePrompt $true
  $one=Wait-SmokeTurn 2
  Write-Output ($one|Select-Object status,error,written,change,calls,usage,isolated,defaultSpeed|ConvertTo-Json -Compress -Depth 6)
  if($one.status -ne 'needs_review' -or !$one.defaultSpeed -or !$one.isolated){throw 'First authorized turn did not complete in its isolated profile'}
  if($server){
   $server.StandardInput.WriteLine('count')
   if($server.StandardOutput.ReadLine() -ne '2'){throw 'Expected one tool call and completion'}
   Wait-Evidence 'local-verified'
   if($one.usage[1].units.input -ne 22 -or $one.usage[1].micros -ne 58 -or $one.usage[1].estimated){throw 'Unexpected usage or charge'}
   Write-Output 'Loopback verified both charges with the test credential'
  }
  if(!$one.written -or !$one.change){throw 'Created file or diff not confirmed'}
  $null=Wait-Control Accept
  Press-Control Diff
  $null=Wait-Control DiffFile0
  Press-Control DiffMode
  Wait-Evidence $marker
  Press-Control Checks
  (Get-Field Goal).SetValue('Read outman-smoke.txt from disk using Get-Content exactly once. No changes, no other actions, no subagents. Reply only with the file contents.')
  Press-Control Send
  Answer-SmokePrompt $true
  $two=Wait-SmokeTurn 3
  Write-Output ($two|Select-Object status,error,written,change,read,resumed,calls,usage,isolated,defaultSpeed|ConvertTo-Json -Compress -Depth 6)
  if($two.status -ne 'needs_review' -or !$two.written -or !$two.read -or !$two.resumed -or !$two.defaultSpeed -or $two.calls -notcontains 'commandExecution'){throw 'Second turn did not confirm the file and resumed session'}
  # The database can finish before WinUI consumes the last event. Closing during
  # that gap would send an apparently running task to the tray.
  $null=Wait-Control Accept
  Write-Output 'Two authorized Codex turns verified disk, diff and resumed file read'
  if($server){
   Close-TestWindow
   $null = & node "$root/tests/fixtures/codex-smoke.mjs" $testId report loopback
   if($LASTEXITCODE){throw 'Cannot produce test report'}
   foreach($file in Get-ChildItem -LiteralPath $smokeProfile -File -Recurse -Force){
    if($file.LinkType){continue}
    $bytes=[IO.File]::ReadAllBytes($file.FullName)
    if([Text.Encoding]::UTF8.GetString($bytes).Contains($sample.marker) -or [Text.Encoding]::Unicode.GetString($bytes).Contains($sample.marker)){throw 'Test credential was persisted'}
   }
   Write-Output 'T08 synthetic marker absent from profile, worktrees, history, logs, database and report'
  }
 }finally{
  if($proc -and !$proc.HasExited){
   if(!$proc.CloseMainWindow() -or !$proc.WaitForExit(6000)){$proc.Kill();$null=$proc.WaitForExit(5000)}
  }
  if($server){
   $server.StandardInput.Close()
   if(!$server.WaitForExit(3000)){$server.Kill()}
  }
  if((Test-Path -LiteralPath $smokeProfile) -and (Resolve-Path -LiteralPath $smokeProfile).Path -eq $smokeProfile -and !(Get-Item $smokeProfile).LinkType){
   Remove-Item -LiteralPath $smokeProfile -Recurse -Force
  }
 }
}
