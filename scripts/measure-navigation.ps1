param(
 [Parameter(Mandatory)][string]$Executable,
 [ValidateRange(1,20)][int]$Cycles=8
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$root=Split-Path -Parent $PSScriptRoot
$id=[guid]::NewGuid().ToString('N')
$fixture=Join-Path ([IO.Path]::GetTempPath()) "AW-UI-$id"
$exe=(Resolve-Path -LiteralPath $Executable).Path
& node (Join-Path $root 'tests/fixtures/activity.mjs') $id
if($LASTEXITCODE){throw 'Could not prepare the isolated navigation fixture'}
$info=[Diagnostics.ProcessStartInfo]::new()
$info.FileName=$exe
$info.WorkingDirectory=Split-Path -Parent $exe
$info.Arguments="--ui-test=$id"
$info.UseShellExecute=$false
$app=[Diagnostics.Process]::Start($info)
$latencies=New-Object 'System.Collections.Generic.List[double]'
$cpuStart=0.0
$node=$null
try{
 $statusCondition=[Windows.Automation.PropertyCondition]::new(
  [Windows.Automation.AutomationElement]::AutomationIdProperty,'Status')
 $timer=[Diagnostics.Stopwatch]::StartNew()
 $window=$null
 while($timer.Elapsed.TotalSeconds -lt 90){
  $app.Refresh();if($app.HasExited){throw "Outman exited with code $($app.ExitCode)"}
  if($app.MainWindowHandle -ne [IntPtr]::Zero){
   $window=[Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
   $status=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$statusCondition)
   if($status -and $status.Current.Name -in '就绪','Ready'){break}
  }
  Start-Sleep -Milliseconds 100
 }
 if(!$window){throw 'No Outman window'}
 $readyMs=[math]::Round($timer.Elapsed.TotalMilliseconds)
 $service=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($app.Id) AND Name='node.exe'")
 if($service.Count -ne 1){throw "Expected one private Node service, found $($service.Count)"}
 $node=Get-Process -Id $service[0].ProcessId
 $cpuStart=$app.CPU
 $targets=@(
  @{button='Overview'; page='OverviewTitle'},
  @{button='Artifacts'; page='ArtifactsTitle'},
  @{button='Schedule'; page='ScheduleTitle'},
  @{button='Usage'; page='UsageTitle'},
  @{button='New'; page='Goal'}
 )
 foreach($cycle in 1..$Cycles){
  foreach($target in $targets){
   $condition=[Windows.Automation.PropertyCondition]::new(
    [Windows.Automation.AutomationElement]::AutomationIdProperty,$target.button)
   $button=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
   if(!$button -or !$button.Current.IsEnabled){throw "Missing navigation button $($target.button)"}
   $start=[Diagnostics.Stopwatch]::StartNew()
   $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
   $pageCondition=[Windows.Automation.PropertyCondition]::new(
    [Windows.Automation.AutomationElement]::AutomationIdProperty,$target.page)
   $arrived=$false
   while($start.Elapsed.TotalSeconds -lt 30){
    $page=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$pageCondition)
    if($page -and !$page.Current.IsOffscreen -and !$page.Current.BoundingRectangle.IsEmpty){$arrived=$true;break}
    Start-Sleep -Milliseconds 25
   }
   if(!$arrived){throw "Page $($target.button) did not become visible"}
   $latencies.Add($start.Elapsed.TotalMilliseconds)
  }
 }
 $sorted=@($latencies|Sort-Object)
 [pscustomobject]@{
  Cycles=$Cycles
  Transitions=$latencies.Count
  ReadyMilliseconds=$readyMs
  SwitchMeanMilliseconds=[math]::Round(($latencies|Measure-Object -Average).Average,1)
  SwitchMedianMilliseconds=[math]::Round($sorted[[int][math]::Floor(($sorted.Count-1)/2)],1)
  SwitchP95Milliseconds=[math]::Round($sorted[[int][math]::Ceiling($sorted.Count*.95)-1],1)
  SwitchMaxMilliseconds=[math]::Round(($latencies|Measure-Object -Maximum).Maximum,1)
  AppCpuDuringTransitionsSeconds=[math]::Round($app.CPU-$cpuStart,3)
 }
}finally{
 if($app -and !$app.HasExited){
  $null=$app.CloseMainWindow()
  if(!$app.WaitForExit(20000)){$app.Kill();$app.WaitForExit();throw 'Outman did not shut down'}
 }
 if($node -and !$node.WaitForExit(5000)){throw 'Private Node did not stop with Outman'}
 if(Test-Path -LiteralPath $fixture){
  $temp=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
  $target=[IO.Path]::GetFullPath($fixture)
  if(!$target.StartsWith($temp,[StringComparison]::OrdinalIgnoreCase) -or
    (Split-Path -Leaf $target) -ne "AW-UI-$id" -or (Get-Item -LiteralPath $target).LinkType){
   throw 'Refusing to remove an unexpected navigation fixture path'
  }
  Remove-Item -LiteralPath $target -Recurse -Force
 }
}
