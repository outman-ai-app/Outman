param([ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'; $root=Split-Path $PSScriptRoot;Set-Location $root
& "$PSScriptRoot/check-workspace.ps1"
if(!(Test-Path apps/server/.output/server/index.mjs)){pnpm build:server;if($LASTEXITCODE){throw 'Nitro build failed'}}
$finder=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
if(Test-Path $finder){$ms=& $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\**\Bin\MSBuild.exe'|Select-Object -First 1}
if($ms){& $ms apps/windows/AgentWorkspace.sln /restore /m /p:Configuration=$Configuration /p:Platform=x64;if($LASTEXITCODE){throw 'MSBuild failed'}}
elseif(Test-Path .tools/gen/winrt/Microsoft.UI.Xaml.h){& "$PSScriptRoot/native.ps1" -Configuration $Configuration; & "$PSScriptRoot/native.ps1" -Configuration $Configuration -Tests}
else{throw 'Install Visual Studio 2022 Desktop development with C++, MSVC v143 and Windows 11 SDK via https://visualstudio.microsoft.com/downloads/'}
