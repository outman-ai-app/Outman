# Windows PowerShell 5.1, no developer tools required. Launch the real entry
# point without --demo or --ui-test. All environment changes are child-only.
param([Parameter(Mandatory)][string]$Executable)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$exe=(Get-Item -LiteralPath $Executable).FullName
$app=Split-Path $exe
$node=Join-Path $app 'service\node.exe'
$temp=[IO.Path]::GetTempPath()
$profileDir=Join-Path $temp ('Outman Alpha '+[guid]::NewGuid().ToString('N'))
$data=Join-Path $profileDir 'AgentWorkspace'
$db=Join-Path $data 'workspace.sqlite'
$info=New-Object System.Diagnostics.ProcessStartInfo
$info.FileName=$exe
$info.WorkingDirectory=$app
$info.UseShellExecute=$false
$info.WindowStyle='Hidden'
$info.EnvironmentVariables.Clear()
foreach($name in 'SystemRoot','WINDIR','ComSpec','PATHEXT','ProgramFiles','ProgramFiles(x86)','ProgramData','SystemDrive','PUBLIC'){
 $value=[Environment]::GetEnvironmentVariable($name)
 if($value){$info.EnvironmentVariables[$name]=$value}
}
foreach($name in 'HOME','USERPROFILE','LOCALAPPDATA','APPDATA','TEMP','TMP'){
 $info.EnvironmentVariables[$name]=$profileDir
}
$info.EnvironmentVariables['PATH']="$env:SystemRoot\System32"
function Wait-PortableControl([string]$id,[string]$label){
 $condition=New-Object Windows.Automation.PropertyCondition([Windows.Automation.AutomationElement]::AutomationIdProperty,$id)
 for($i=0;$i -lt 120;$i++){
  $proc.Refresh()
  if($proc.HasExited){throw "Unexpected exit: $($proc.ExitCode)"}
  if($proc.MainWindowHandle -ne [IntPtr]::Zero){
   $window=[Windows.Automation.AutomationElement]::FromHandle($proc.MainWindowHandle)
   $item=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
   if($item -and (!$label -or $item.Current.Name -ceq $label)){return $item}
  }
  Start-Sleep -Milliseconds 250
 }
 throw "Control did not reach expected state: $id $label"
}
$null=New-Item -ItemType Directory -Path $profileDir
try{
 Write-Output "Windows $([Environment]::OSVersion.Version) 64-bit=$([Environment]::Is64BitOperatingSystem) executable=$exe"
 foreach($pass in 1,2){
  $proc=[Diagnostics.Process]::Start($info)
  try{
   $expected=if($pass -eq 1){[string][char]0x5c31+[char]0x7eea}else{'Ready'}
   $null=Wait-PortableControl Status $expected
   $null=Wait-PortableControl ChatLabel
   $service=@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'")
   if($service.Count -ne 1 -or $service[0].ExecutablePath -ne $node){throw 'Bundled Node not running'}
   $child=Get-Process -Id $service[0].ProcessId
   if($proc.Modules.FileName -notcontains (Join-Path $app 'Microsoft.ui.xaml.dll')){throw 'Bundled WinUI not loaded'}
   if(!(Test-Path -LiteralPath $db)){throw 'Missing local database'}
   if($pass -eq 1){
    $language=Wait-PortableControl Language
    $language.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    $null=Wait-PortableControl Status 'Ready'
   }
  }catch{
   Write-Warning $_.Exception.Message
   throw
  }finally{
   if(!$proc.HasExited){
    $proc.Refresh()
    if(!$proc.CloseMainWindow()){Write-Warning 'No main window to close'}
    if(!$proc.WaitForExit(12000)){$proc.Kill();$proc.WaitForExit();throw 'Shutdown timeout'}
   }
  }
  if($proc.ExitCode -ne 0 -or !$child.WaitForExit(5000)){throw 'Unclean desktop or service shutdown'}
  & $node -e "const db=new (require('node:sqlite').DatabaseSync)(process.argv[1],{readOnly:true});if(db.prepare('PRAGMA quick_check').get().quick_check!=='ok'||db.prepare('SELECT count(*) AS n FROM tasks').get().n!==0)process.exitCode=1;db.close()" $db
  if($LASTEXITCODE){throw 'Database check failed'}
  Write-Output "Pass $pass OK: local WinUI, bundled Node, SQLite, empty workspace, graceful exit"
 }
 Write-Output 'Portable startup and preference restore passed with System32-only PATH'
}finally{
 if((Resolve-Path -LiteralPath $profileDir).Path -ne $profileDir -or (Get-Item -LiteralPath $profileDir).LinkType){throw 'Unexpected test profile'}
 Remove-Item -LiteralPath $profileDir -Recurse -Force
}
