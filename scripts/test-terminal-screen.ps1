function Test-TerminalScreen {
 . "$PSScriptRoot/test-layout.ps1"
 . "$PSScriptRoot/test-input.ps1"
 node "$root/tests/fixtures/activity.mjs" $testId
 if($LASTEXITCODE){throw 'Could not prepare the isolated completed task'}
 Open-TestWindow -Local
 Set-DemoSize 1250 760
 Press-Control Console
 $probe=Join-Path (Split-Path $Executable) 'NativeTests.exe'
 if(!(Test-Path -LiteralPath $probe)){$probe=(Resolve-Path "$root/apps/windows/x64/$Configuration/NativeTests.exe").Path}
 $command='"'+$probe+'" --vt-screen-probe'
 (Get-Field Line).SetValue($command)
 (Wait-Control Line).SetFocus()
 Press-Key 13
 Wait-Evidence 'SCREEN-PROBE'
 $screen=Wait-Control LogView
 for($attempt=0;$attempt -lt 80 -and $screen.Current.ItemStatus -notmatch 'screen$';$attempt++){
  Start-Sleep -Milliseconds 100
  $screen=Wait-Control LogView
 }
 if($screen.Current.ItemStatus -notmatch 'screen$'){
  $details=Find-Control Details
  $shown=if($details){$details.Current.Name}else{''}
  throw "VT screen mode was not exposed, status=$($screen.Current.ItemStatus), details=$($shown.Substring(0,[math]::Min(500,$shown.Length)))"
 }
 (Wait-Control Line).SetFocus()
 Press-Key 38
 Press-Key 81
 try{Wait-Evidence 'UP\+TEXT-OK'}catch{
  $details=Find-Control Details
  if($details){Write-Output "VT probe tail: $($details.Current.Name.Substring([math]::Max(0,$details.Current.Name.Length-400)))"}
  throw
 }
 for($attempt=0;$attempt -lt 80 -and (Wait-Control LogView).Current.ItemStatus -match 'screen$';$attempt++){
  Start-Sleep -Milliseconds 100
 }
 if((Wait-Control LogView).Current.ItemStatus -notmatch 'log$'){throw 'Alternate screen did not restore the primary terminal log'}
 Write-Output 'Alternate screen, application cursor mode, arrow-key VT input, text input and primary-screen restore passed'
}
