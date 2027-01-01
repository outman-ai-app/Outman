param(
 [Parameter(Mandatory)][string]$Executable,
 [ValidateRange(2,2000)][int]$Turns=100,
 [ValidateRange(64,8192)][int]$ReplyCharacters=1024,
 [ValidateRange(256,4096)][int]$MemoryLimitMB=1400
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$root=Split-Path -Parent $PSScriptRoot
$exe=(Resolve-Path -LiteralPath $Executable).Path
$id=[guid]::NewGuid().ToString('N')
$fixtureDir=Join-Path ([IO.Path]::GetTempPath()) "AW-UI-$id"
Write-Output "Preparing $Turns synthetic turns, $ReplyCharacters characters each"
& node (Join-Path $root 'tests/fixtures/activity.mjs') $id --stress $Turns $ReplyCharacters
if($LASTEXITCODE){throw 'Could not prepare the isolated long-thread fixture'}
$info=[Diagnostics.ProcessStartInfo]::new()
$info.FileName=$exe
$info.WorkingDirectory=Split-Path -Parent $exe
$info.Arguments="--ui-test=$id"
$info.UseShellExecute=$false
$app=[Diagnostics.Process]::Start($info)
function Find-Control([string]$name){
 $condition=[Windows.Automation.PropertyCondition]::new(
  [Windows.Automation.AutomationElement]::AutomationIdProperty,$name)
 return $window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
}
function Wait-Control([string]$name,[int]$seconds=60){
 $timer=[Diagnostics.Stopwatch]::StartNew()
 while($timer.Elapsed.TotalSeconds -lt $seconds){
  $app.Refresh();if($app.HasExited){throw "Outman exited with code $($app.ExitCode)"}
  if($app.WorkingSet64/1MB -gt $MemoryLimitMB){throw "Thread stress exceeded ${MemoryLimitMB}MB safety limit while waiting for $name"}
  $control=Find-Control $name
  if($control -and $control.Current.IsEnabled){return $control}
  Start-Sleep -Milliseconds 100
 }
 throw "Timed out waiting for $name"
}
try{
 $condition=[Windows.Automation.PropertyCondition]::new(
  [Windows.Automation.AutomationElement]::AutomationIdProperty,'Status')
 $startup=[Diagnostics.Stopwatch]::StartNew()
 $status=$null
 while($startup.Elapsed.TotalSeconds -lt 90){
  $app.Refresh();if($app.HasExited){throw "Outman exited during startup with code $($app.ExitCode)"}
  if($app.MainWindowHandle -ne [IntPtr]::Zero){
   $window=[Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
   $status=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
   if($status -and $status.Current.Name -in '就绪','Ready'){break}
  }
  Start-Sleep -Milliseconds 100
 }
 if(!$status -or $status.Current.Name -notin '就绪','Ready'){throw 'Ready state timeout'}
 $readyMs=[math]::Round($startup.Elapsed.TotalMilliseconds)
 Write-Output "Ready after ${readyMs}ms, working set $([math]::Round($app.WorkingSet64/1MB,1))MB"
 if($app.WorkingSet64/1MB -gt $MemoryLimitMB){throw "Thread stress exceeded ${MemoryLimitMB}MB safety limit"}
 $flow=Wait-Control Flow
 $null=Wait-Control "CopyReply$Turns" 120
 $initialElements=$flow.FindAll([Windows.Automation.TreeScope]::Descendants,
  [Windows.Automation.Condition]::TrueCondition).Count
 $app.Refresh()
 $initialRss=[math]::Round($app.WorkingSet64/1MB,1)
 $initialCpu=$app.CPU
 $pages=0
 $pageTimes=New-Object 'System.Collections.Generic.List[double]'
 while($true){
  $earlier=Find-Control Earlier
  if(!$earlier){break}
  if(!$earlier.Current.IsEnabled){
   Start-Sleep -Milliseconds 100
   $earlier=Find-Control Earlier
   if(!$earlier -or !$earlier.Current.IsEnabled){break}
  }
  $before=$flow.FindAll([Windows.Automation.TreeScope]::Descendants,
   [Windows.Automation.Condition]::TrueCondition).Count
  $page=[Diagnostics.Stopwatch]::StartNew()
  $earlier.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
  $loaded=$false
  while($page.Elapsed.TotalSeconds -lt 60){
   Start-Sleep -Milliseconds 100
   $app.Refresh()
   if($app.WorkingSet64/1MB -gt $MemoryLimitMB){throw "Thread stress exceeded ${MemoryLimitMB}MB safety limit while loading history"}
   $earlier=Find-Control Earlier
   if(!$earlier -or $earlier.Current.IsEnabled){$loaded=$true;break}
  }
  if(!$loaded){throw "Earlier page did not finish after page $($pages+1)"}
  $count=$flow.FindAll([Windows.Automation.TreeScope]::Descendants,
   [Windows.Automation.Condition]::TrueCondition).Count
  if($count -le $before){throw "Page $($pages+1) returned without adding visible history"}
  $pages++
  $pageTimes.Add($page.Elapsed.TotalMilliseconds)
  Write-Output "Loaded history page $pages in $([math]::Round($page.Elapsed.TotalMilliseconds))ms, working set $([math]::Round($app.WorkingSet64/1MB,1))MB"
  if($pages -gt 100){throw 'Unexpectedly many conversation pages'}
 }
 $app.Refresh()
 $finalRss=[math]::Round($app.WorkingSet64/1MB,1)
 $finalCpu=[math]::Round($app.CPU-$initialCpu,3)
 $turnElements=@($flow.FindAll([Windows.Automation.TreeScope]::Descendants,
  [Windows.Automation.Condition]::TrueCondition) | Where-Object {$_.Current.Name -match '^合成回复 \d+ ·'})
 if($turnElements.Count -ne $Turns){throw "Expected $Turns distinct rendered turns, found $($turnElements.Count)"}
 [pscustomobject]@{
  Turns=$Turns
  ReplyCharacters=$ReplyCharacters
  ReadyMilliseconds=$readyMs
  InitialVisibleElements=$initialElements
  EarlierPages=$pages
  RenderedTurns=$turnElements.Count
  PageLoadMeanMilliseconds=if($pages){[math]::Round(($pageTimes|Measure-Object -Average).Average)}else{0}
  PageLoadMaxMilliseconds=if($pages){[math]::Round(($pageTimes|Measure-Object -Maximum).Maximum)}else{0}
  AppWorkingSetBeforePagesMB=$initialRss
  AppWorkingSetAfterPagesMB=$finalRss
  AppCpuDuringPageLoadsSeconds=$finalCpu
 }
}finally{
 if($app -and !$app.HasExited){
  $null=$app.CloseMainWindow()
  if(!$app.WaitForExit(20000)){$app.Kill();$app.WaitForExit();throw 'Outman did not shut down'}
 }
 if(Test-Path -LiteralPath $fixtureDir){
  $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
  $target=[IO.Path]::GetFullPath($fixtureDir)
  if(!$target.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase) -or
    (Split-Path -Leaf $target) -ne "AW-UI-$id" -or (Get-Item -LiteralPath $target).LinkType){
   throw 'Refusing to remove an unexpected stress fixture path'
  }
  Remove-Item -LiteralPath $target -Recurse -Force
 }
}
