param(
 [Parameter(Mandatory)][string]$Executable,
 [ValidateRange(10,600)][int]$SampleSeconds=60,
 [ValidateRange(1,10)][int]$IntervalSeconds=2
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$exe=(Resolve-Path -LiteralPath $Executable).Path
$info=[Diagnostics.ProcessStartInfo]::new()
$info.FileName=$exe
$info.WorkingDirectory=Split-Path -Parent $exe
$info.Arguments='--demo --ui-test='+[guid]::NewGuid().ToString('N')
$info.UseShellExecute=$false
$started=[Diagnostics.Stopwatch]::StartNew()
$app=[Diagnostics.Process]::Start($info)
$node=$null
try{
 $condition=[Windows.Automation.PropertyCondition]::new(
  [Windows.Automation.AutomationElement]::AutomationIdProperty,'Status')
 $ready=$false
 while($started.Elapsed.TotalSeconds -lt 90){
  $app.Refresh()
  if($app.HasExited){throw "Outman exited during startup with code $($app.ExitCode)"}
  if($app.MainWindowHandle -ne [IntPtr]::Zero){
   $window=[Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
   $status=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
   if($status -and $status.Current.Name -in '就绪','Ready'){$ready=$true;break}
  }
  Start-Sleep -Milliseconds 100
 }
 if(!$ready){throw 'Timed out waiting for the interactive ready state'}
 $startupMs=[math]::Round($started.Elapsed.TotalMilliseconds)
 $service=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($app.Id) AND Name='node.exe'")
 if($service.Count -ne 1){throw "Expected one private Node process, found $($service.Count)"}
 $node=Get-Process -Id $service[0].ProcessId
 $appCpuStart=$app.CPU
 $nodeCpuStart=$node.CPU
 $appRss=New-Object 'System.Collections.Generic.List[double]'
 $nodeRss=New-Object 'System.Collections.Generic.List[double]'
 $samples=[math]::Ceiling($SampleSeconds/$IntervalSeconds)
 for($i=0;$i -lt $samples;$i++){
  Start-Sleep -Seconds $IntervalSeconds
  $app.Refresh();$node.Refresh()
  if($app.HasExited -or $node.HasExited){throw 'A process exited during idle sampling'}
  $appRss.Add($app.WorkingSet64/1MB)
  $nodeRss.Add($node.WorkingSet64/1MB)
 }
 $actualSeconds=$samples*$IntervalSeconds
 [pscustomobject]@{
  Executable=$exe
  Mode='Offline demo, no model calls'
  ReadyMilliseconds=$startupMs
  IdleSampleSeconds=$actualSeconds
  AppCpuSeconds=[math]::Round($app.CPU-$appCpuStart,3)
  NodeCpuSeconds=[math]::Round($node.CPU-$nodeCpuStart,3)
  AppWorkingSetMeanMB=[math]::Round(($appRss|Measure-Object -Average).Average,1)
  AppWorkingSetMaxMB=[math]::Round(($appRss|Measure-Object -Maximum).Maximum,1)
  NodeWorkingSetMeanMB=[math]::Round(($nodeRss|Measure-Object -Average).Average,1)
  NodeWorkingSetMaxMB=[math]::Round(($nodeRss|Measure-Object -Maximum).Maximum,1)
 }
}finally{
 if($app -and !$app.HasExited){
  $null=$app.CloseMainWindow()
  if(!$app.WaitForExit(12000)){$app.Kill();$app.WaitForExit();throw 'Outman did not close gracefully'}
 }
 if($node -and !$node.WaitForExit(5000)){throw 'Private Node did not stop with Outman'}
}
