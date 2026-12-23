param([Parameter(Mandatory)][string]$Out)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$app="$root/.tools/microsoft.windowsappsdk"
if(!(Test-Path $app)){$app="$HOME/.nuget/packages/microsoft.windowsappsdk/1.7.260224002"}
$kit="$root/.tools/microsoft.windows.sdk.cpp/c/bin/10.0.26100.0/x64/mt.exe"
if(!(Test-Path $kit)){$kit=(Get-Item 'C:/Program Files (x86)/Windows Kits/10/bin/*/x64/mt.exe'|Sort-Object FullName|Select-Object -Last 1).FullName}
$redist=Get-Item "$root/.tools/vs/Contents/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT" -ErrorAction SilentlyContinue |Select-Object -Last 1
if(!$redist){$finder=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe';$installation=& $finder -latest -products '*' -property installationPath;$redist=Get-Item "$installation/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT"|Select-Object -Last 1}
if(!$redist){throw 'Missing VC143.CRT'}
Copy-Item "$redist/*.dll" $Out -Force
$zip=[IO.Compression.ZipFile]::OpenRead("$app/tools/MSIX/win10-x64/Microsoft.WindowsAppRuntime.1.7.msix")
try{foreach($entry in $zip.Entries){if($entry.FullName -match '^(zh-CN|en-US)/[\w.]+\.mui$'){
 $dest=Join-Path $Out $entry.FullName
 New-Item -ItemType Directory -Force -Path (Split-Path $dest)|Out-Null
 [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$dest,$true)
}
if($entry.Name -eq $entry.FullName -and $entry.Name -match '\.(dll|pri|winmd)$' -and $entry.Name -notmatch 'WebView|\.AI\.|Vision|Workloads|Widgets'){
 [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,(Join-Path $Out $entry.Name),$true)
}}}finally{$zip.Dispose()}
$manifest=[xml]'<assembly manifestVersion="1.0" xmlns="urn:schemas-microsoft-com:asm.v1"><application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness></windowsSettings></application></assembly>'
foreach($file in Get-ChildItem "$app/manifests" -Recurse -Filter '*.manifest'){
 $doc=[xml](Get-Content $file.FullName -Raw)
 foreach($node in $doc.assembly.file){if($node.name -and (Test-Path (Join-Path $Out $node.name))){$null=$manifest.DocumentElement.AppendChild($manifest.ImportNode($node,$true))}}
}
$manifest.Save("$Out/native.manifest")
for($attempt=1;$attempt -le 4;$attempt++){
 $result=& $kit -nologo -manifest "$Out/native.manifest" "-outputresource:$Out/AgentWorkspace.exe;#1" 2>&1
 if(!$LASTEXITCODE){break}
 if($attempt -eq 4 -or ($result -join ' ') -notmatch 'c101008d'){throw "Native manifest embedding failed. $result"}
 Write-Warning "Manifest write failed on attempt $attempt. Retrying."
 Start-Sleep -Milliseconds (500*$attempt)
}
Copy-Item "$app/license.txt" "$Out/WindowsAppSDK-LICENSE.txt" -Force
Copy-Item "$app/NOTICE.txt" "$Out/WindowsAppSDK-NOTICE.txt" -Force
