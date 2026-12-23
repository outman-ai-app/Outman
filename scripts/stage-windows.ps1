param([string]$Out)
$ErrorActionPreference='Stop';$root=Split-Path $PSScriptRoot
if(!(Test-Path "$root/apps/server/.output/boot.mjs")){throw 'Run pnpm build:server first'}
Copy-Item "$root/apps/windows/AgentWorkspace/Views/Workspace.xaml" $Out -Force
foreach($lang in 'zh-CN','en-US'){
 $xml=[xml](Get-Content "$root/apps/windows/AgentWorkspace/Localization/$lang/Resources.resw" -Raw -Encoding UTF8)
 $strings=[ordered]@{};foreach($row in $xml.root.data){$strings[$row.name]=$row.value}
 $strings|ConvertTo-Json|Set-Content "$Out/$lang.json" -Encoding utf8NoBOM
}
$service=Join-Path $Out 'service';New-Item -ItemType Directory -Force -Path $service|Out-Null
foreach($f in 'boot.mjs','server','packages'){Copy-Item -LiteralPath "$root/apps/server/.output/$f" -Destination $service -Recurse -Force}
Copy-Item -LiteralPath (Get-Command node.exe).Source -Destination $service -Force
