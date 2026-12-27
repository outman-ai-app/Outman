function Read-ClaudeSmokeState {
 $raw=& node "$root/tests/fixtures/claude-smoke.mjs" $testId state
 if($LASTEXITCODE){throw 'Cannot inspect isolated Claude smoke'}
 $raw|ConvertFrom-Json
}
function Wait-ClaudeSmokeState([string[]]$states){
 for($i=0;$i -lt 180;$i++){
  if($proc.HasExited){throw "Window exited $($proc.ExitCode) during Claude smoke"}
  $state=Read-ClaudeSmokeState
  if($state.status -in $states){return $state}
  if($state.status -eq 'failed'){throw "Claude run failed: $($state.error)"}
  Start-Sleep -Milliseconds 500
 }
 throw "Claude smoke timed out in state $((Read-ClaudeSmokeState).status)"
}
function Start-ClaudeSmokeTurn([string]$message,[int]$expectedRuns){
 (Get-Field Goal).SetValue($message)
 Press-Control $(if($expectedRuns -eq 1){'Start'}else{'Send'})
 for($i=0;$i -lt 180;$i++){
  if($proc.HasExited){throw "Window exited $($proc.ExitCode) during Claude turn"}
  $state=Read-ClaudeSmokeState
  if($state.runs -gt $expectedRuns){throw "Unexpected Claude run count $($state.runs)"}
  if($state.status -eq 'failed'){throw "Claude run failed: $($state.error)"}
  if($state.runs -eq $expectedRuns -and $state.status -eq 'waiting_approval'){
   $null=Wait-Control Allow
   Press-Control Allow
   (Wait-Control PrimaryButton).GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  }elseif($state.runs -eq $expectedRuns -and $state.status -eq 'needs_review'){
   return $state
  }
  Start-Sleep -Milliseconds 500
 }
 throw "Claude turn timed out: $((Read-ClaudeSmokeState).status)"
}
function Test-ClaudeSmoke {
 if(!$AllowPaidClaudeCodeProxy){throw 'Real Claude testing requires -AllowPaidClaudeCodeProxy'}
 $script:CredentialSmoke=$true
 $script:smokeProfile=Join-Path ([IO.Path]::GetTempPath()) "AW-UI-$testId"
 try{
  if(Test-Path -LiteralPath $smokeProfile){throw 'Claude smoke profile already exists'}
  $prepared=& node "$root/tests/fixtures/claude-smoke.mjs" $testId prepare
  if($LASTEXITCODE){throw 'Cannot prepare isolated Claude profile'}
  Write-Output $prepared
  . "$PSScriptRoot/test-layout.ps1"
  Open-TestWindow -Local
  $channels=(Wait-Control ComposerChannel).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $channels.Expand()
  $entry=$window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) |
   Where-Object {$_.Current.Name -eq 'codeproxy全模型'} |
   Select-Object -First 1
  if(!$entry){
   $choices=(($window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition) |
     ForEach-Object {$_.Current.Name}) -join ' | ')
   throw "Saved CodeProxy Claude channel is unavailable: $choices"
  }
  $entry.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($channels.Current.ExpandCollapseState -ne 'Collapsed'){$channels.Collapse()}
  $agentPicker=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $agentPicker.Expand()
  $agentChoice=Wait-Control 'claude' -ByName
  $agentChoice.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($agentPicker.Current.ExpandCollapseState -ne 'Collapsed'){$agentPicker.Collapse()}
  if((Get-Field ComposerModel).Current.Value -ne 'claude-sonnet-4-6'){throw 'Claude smoke model was not selected'}
  $marker='OUTMAN-'+$testId.Substring(0,8)
  $first="In this empty test worktree use the Write tool once to create outman-claude-smoke.txt with exactly this single line: $marker. Do not run shell commands or make any other changes. Reply only OK."
  $one=Start-ClaudeSmokeTurn $first 1
  if(!$one.written -or !$one.change -or 'Write' -notin $one.toolCalls){throw 'Claude did not create the expected file and diff'}
  Press-Control Accept
  $second='Use the Read tool once to read outman-claude-smoke.txt from disk and reply with its exact contents. Do not change any files.'
  $two=Start-ClaudeSmokeTurn $second 2
  if(!$two.read -or 'Read' -notin $two.toolCalls){throw 'Claude did not read back the file'}
  Press-Control Accept
  $final=Read-ClaudeSmokeState
  Write-Output ($final|Select-Object status,agent,model,runs,written,change,read,toolCalls,usage|ConvertTo-Json -Compress -Depth 6)
  Write-Output 'T06 Claude Code via CodeProxy Anthropic Messages passed write, approval, diff, resumed read and usage'
  $script:smokePassed=$true
 }finally{
  if($proc){
   try{Close-TestWindow}catch{
    Write-Output "Isolated Claude window required forced shutdown: $($_.Exception.Message)"
    if(!$proc.HasExited){$proc.Kill();$proc.WaitForExit(5000)}
   }
  }
  if($smokePassed -and (Test-Path -LiteralPath $smokeProfile) -and
     (Resolve-Path -LiteralPath $smokeProfile).Path -eq $smokeProfile -and
     !(Get-Item -LiteralPath $smokeProfile).LinkType){
   Remove-Item -LiteralPath $smokeProfile -Recurse -Force
  }
 }
}
