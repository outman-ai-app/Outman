param([switch]$SkipBuild,[ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Variant)
$ErrorActionPreference='Stop';$root=Split-Path $PSScriptRoot;Set-Location $root
if(!$SkipBuild){pnpm build:server;if($LASTEXITCODE){throw 'Nitro build failed'};& "$PSScriptRoot/build-windows.ps1" -Configuration Release}
$node=(Get-Command node.exe).Source;$sig=Get-AuthenticodeSignature $node
if($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'OpenJS Foundation' -or (& $node -p "process.version+' '+process.arch") -ne 'v24.16.0 x64'){throw 'Expected signed OpenJS Node 24.16.0 x64'}
$dist=Join-Path $root 'dist'
if($Variant){$dist=Join-Path $dist $Variant}
$out=Join-Path $dist 'windows-x64'
if(Test-Path $out){if((!(Test-Path "$out/outman.exe") -and !(Test-Path "$out/AgentWorkspace.exe")) -or (Get-Item $out).LinkType){throw 'Unexpected output folder'};Rename-Item -LiteralPath $out -NewName ('previous-'+[guid]::NewGuid())}
New-Item -ItemType Directory -Force -Path $out|Out-Null
Copy-Item apps/windows/x64/Release/outman.exe $out
& "$PSScriptRoot/stage-windows.ps1" $out
& "$PSScriptRoot/portable.ps1" $out
$license="$root/.tools/Node-LICENSE.txt"
if(!(Test-Path $license)){New-Item -ItemType Directory -Force .tools|Out-Null;Invoke-WebRequest https://raw.githubusercontent.com/nodejs/node/v24.16.0/LICENSE -OutFile $license}
Copy-Item $license "$out/service/LICENSE.txt"
$archive="$dist/outman-windows-x64.zip";$temp="$dist/$([guid]::NewGuid()).zip"
[IO.Compression.ZipFile]::CreateFromDirectory($out,$temp,[IO.Compression.CompressionLevel]::Fastest,$false)
Move-Item -LiteralPath $temp -Destination $archive -Force
Get-FileHash $archive|Format-List
