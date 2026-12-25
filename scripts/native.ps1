param([string]$Configuration='Debug',[switch]$Tests,[ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName=$Configuration)
$ErrorActionPreference='Stop'; $root=Split-Path $PSScriptRoot; Set-Location $root
$tools="$root\.tools";$vc=(Get-Item "$tools\vs\Contents\VC\Tools\MSVC\14.*").FullName;$kit="$tools\microsoft.windows.sdk.cpp\c\Include\10.0.26100.0";$lib="$tools\microsoft.windows.sdk.cpp.x64\c";$app="$tools\microsoft.windowsappsdk"
$env:INCLUDE="$tools\gen;$vc\include;$kit\ucrt;$kit\shared;$kit\um;$kit\winrt;$app\include";$env:LIB="$vc\lib\x64;$tools\store\Contents\VC\Tools\MSVC\14.44.35207\lib\x64;$lib\um\x64;$lib\ucrt\x64;$app\lib\win10-x64"
$out="$root\apps\windows\x64\$OutputName";New-Item -ItemType Directory -Path $out -Force|Out-Null
$name=if($Tests){'NativeTests'}else{'AgentWorkspace'}
$binary=if($Tests){$name}else{'outman'}
$sub=if($Tests){'console'}else{'windows'}
$opt=if($Configuration -eq 'Release'){'/O2'}else{'/Od'}
$compileArgs = @('/nologo','/std:c++20','/EHsc','/permissive-','/bigobj','/utf-8','/MT',$opt,'/DUNICODE','/D_UNICODE','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN')
if($Configuration -eq 'Release' -and !$Tests){$compileArgs += '/DAW_PORTABLE'}
if(!$Tests){
 $project="$root\apps\windows\$name"
 & "$tools\microsoft.windows.sdk.cpp\c\bin\10.0.26100.0\x64\rc.exe" /nologo /i "$project" /fo "$out\$binary.res" "$project\outman.rc"
 if($LASTEXITCODE){throw 'Windows resource compilation failed'}
 $compileArgs += "$out\$binary.res"
}
$compileArgs += @("apps/windows/$name/main.cpp", "/Fo$out\$binary.obj", "/Fe$out\$binary.exe", '/link', "/subsystem:$sub", 'windowsapp.lib','user32.lib','ole32.lib','Microsoft.WindowsAppRuntime.Bootstrap.lib')
& "$vc\bin\Hostx64\x64\cl.exe" @compileArgs
if($LASTEXITCODE){throw 'native compile failed'}
Copy-Item -LiteralPath "$app\runtimes\win-x64\native\Microsoft.WindowsAppRuntime.Bootstrap.dll" -Destination $out -Force
if(!$Tests){& "$PSScriptRoot\stage-windows.ps1" $out;if($Configuration -eq 'Release'){& "$PSScriptRoot\portable.ps1" $out}}
