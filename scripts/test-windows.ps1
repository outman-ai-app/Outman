$ErrorActionPreference='Stop';Set-Location (Split-Path $PSScriptRoot)
if(!(Test-Path 'apps/windows/x64/Debug/NativeTests.exe')){& "$PSScriptRoot/build-windows.ps1"}
$p=Start-Process -FilePath apps/windows/x64/Debug/NativeTests.exe -WindowStyle Hidden -PassThru -Wait
if($p.ExitCode){throw "Native tests failed $($p.ExitCode)"}
Write-Output 'T22 JSON, Markdown, budget fields, Git diff parsing and T07 ConPTY Chinese OK'
