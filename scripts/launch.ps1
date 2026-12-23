param([switch]$Demo)
$ErrorActionPreference='Stop';$app=Join-Path (Split-Path $PSScriptRoot) 'apps/windows/x64/Debug/AgentWorkspace.exe'
if(!(Test-Path $app)){& "$PSScriptRoot/build-windows.ps1"}
if($Demo){& $app --demo}else{& $app}
