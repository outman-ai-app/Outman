$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
$os=Get-CimInstance Win32_OperatingSystem
Write-Output "$($os.Caption) $($os.Version) $([Runtime.InteropServices.RuntimeInformation]::OSArchitecture)"
foreach($name in 'node','pnpm','git','codex','claude'){
 $cmd=Get-Command $name -ErrorAction SilentlyContinue
 if($cmd){Write-Output ('{0}  {1}' -f $name,(& $cmd.Source --version |Select-Object -First 1))}else{Write-Output "$name missing"}
}
$finder=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
if(Test-Path $finder){& $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\**\Bin\MSBuild.exe'}else{Write-Output 'No registered Visual Studio / MSBuild. Desktop C++ v143 and Windows 11 SDK available at https://visualstudio.microsoft.com/downloads/'}
foreach($path in '.tools/vs/Contents/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe','.tools/microsoft.windows.sdk.cpp/c/Include/*/um/windows.h','.tools/gen/winrt/Microsoft.UI.Xaml.h','.tools/microsoft.windowsappsdk/Microsoft.WindowsAppSDK.nuspec'){
 Get-Item $path -ErrorAction SilentlyContinue|Select-Object -ExpandProperty FullName
}
Get-AppxPackage Microsoft.WindowsAppRuntime.1.7 |Where-Object Architecture -eq X64 |Select-Object Name,Version
