param([switch]$ApprovalTimeout,[switch]$RunScreenshots,[ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Variant)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot;Set-Location $root
$dist=Join-Path $root 'dist'
if($Variant){$dist=Join-Path $dist $Variant}
$archive=Get-Item -LiteralPath "$dist/outman-windows-x64.zip"
$dir=Join-Path ([IO.Path]::GetTempPath()) ('工作台 Alpha '+[Guid]::NewGuid())
[IO.Compression.ZipFile]::ExtractToDirectory($archive.FullName,$dir)
try{
 $files=@(Get-ChildItem -LiteralPath "$dist/windows-x64" -File -Recurse -Force)
 if($files.Count -ne @(Get-ChildItem -LiteralPath $dir -File -Recurse -Force).Count){throw 'Archive file count mismatch'}
 foreach($source in $files){
  $file=[IO.Path]::GetRelativePath("$dist/windows-x64",$source.FullName)
  if((Get-FileHash -LiteralPath "$dir/$file").Hash -ne (Get-FileHash -LiteralPath $source.FullName).Hash){throw "Mismatched $file"}
 }
 Write-Output "Verified all $($files.Count) extracted files against release directory"
 foreach($file in 'outman.exe','Workspace.xaml','Microsoft.ui.xaml.dll','zh-CN/Microsoft.ui.xaml.dll.mui','en-US/Microsoft.ui.xaml.dll.mui','service/node.exe','service/LICENSE.txt','service/server/index.mjs','service/boot.mjs','service/packages/storage/src/worker.ts'){
   if(!(Test-Path -LiteralPath "$dir/$file")){throw "Missing $file"}
 }
 $sig=Get-AuthenticodeSignature "$dir/service/node.exe";if($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'OpenJS Foundation'){throw 'Unsigned runtime'}
 & "$dir/service/node.exe" scripts/scan-package.mjs $dir
 if($LASTEXITCODE){throw 'Package scan failed'}
 $previousPackaged=$env:OUTMAN_TEST_PACKAGED
 try{
  $env:OUTMAN_TEST_PACKAGED='1'
  & "$dir/service/node.exe" --test --test-concurrency=2 tests/contract.test.mjs tests/m6.server.test.mjs tests/budget.server.test.mjs tests/m3.server.test.mjs
  if($LASTEXITCODE){throw 'Packaged Nitro regression failed'}
 }finally{$env:OUTMAN_TEST_PACKAGED=$previousPackaged}
 $exe=Join-Path $dir 'outman.exe'
 & "$PSScriptRoot/test-portable.ps1" -Executable $exe
 $version=(Get-Item -LiteralPath $exe).VersionInfo
 if($version.ProductName -cne 'Outman' -or $version.FileDescription -cne 'Outman' -or $version.OriginalFilename -cne 'outman.exe'){throw 'Unexpected outman file properties'}
 $binary=[Text.Encoding]::Latin1.GetString([IO.File]::ReadAllBytes($exe))
 foreach($asset in 'outman.png','codeproxy.png'){
  $source=[IO.File]::ReadAllBytes("$root/apps/windows/AgentWorkspace/Assets/$asset")
  if(!$binary.Contains([Text.Encoding]::Latin1.GetString($source))){throw "Missing embedded $asset"}
 }
 $proc=Start-Process -FilePath $exe -ArgumentList '--ui-test','--demo' -PassThru -WindowStyle Hidden
 try{
  for($i=0;$i -lt 100;$i++){
   if($proc.HasExited){throw "Startup failed $($proc.ExitCode)"}
   $proc.Refresh();$node=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'"|Where-Object ExecutablePath -eq "$dir\service\node.exe"
   if($node -and $proc.MainWindowHandle){$listen=Get-NetTCPConnection -OwningProcess $node.ProcessId -State Listen -ErrorAction SilentlyContinue;if($listen){break}}
   Start-Sleep -Milliseconds 150
  }
  if(!$listen -or @($listen).Count -ne 1 -or $listen.LocalAddress -ne '127.0.0.1'){throw 'Expected one private loopback listener'}
  $res=Invoke-WebRequest -Uri "http://127.0.0.1:$($listen.LocalPort)/api/v1/health" -SkipHttpErrorCheck -NoProxy
  if($res.StatusCode -ne 401){throw 'Unauthenticated access not rejected'}
  if($proc.MainWindowTitle -cnotlike 'Outman · *'){throw 'Unexpected demo window title'}
  $mods=$proc.Modules|ForEach-Object {$_.FileName}
  if(!($mods -contains "$dir\Microsoft.ui.xaml.dll")){throw 'Local WinUI was not loaded'}
  if($mods |Where-Object {[IO.Path]::GetFileName($_) -match 'electron|tauri|flutter|webview2|libcef|chrome_elf|Qt[56]'}){throw 'Unexpected UI module'}
  $children=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id)";if($children.Name -match 'msedge|chrome|electron|flutter'){throw 'Unexpected UI child'}
  Write-Output "Native window, private WinUI, $($mods.Count) loaded modules, private Node, loopback and 401 verified"
 }finally{if(!$proc.HasExited){$null=$proc.CloseMainWindow();if(!$proc.WaitForExit(5000)){$proc.Kill();throw 'Window did not exit'}}}
 Start-Sleep -Milliseconds 700
 if($node -and (Get-Process -Id $node.ProcessId -ErrorAction SilentlyContinue)){throw 'Private Node survived desktop exit'}
 & "$PSScriptRoot/test-ui.ps1" -Executable $exe -ApprovalTimeout:$ApprovalTimeout -RunScreenshots:$RunScreenshots
 Get-FileHash $archive.FullName|Format-List
}catch{
 Write-Warning $_.Exception.Message
 throw
}finally{
 $prefix=Join-Path ([IO.Path]::GetTempPath()) '工作台 Alpha '
 for($attempt=0;Test-Path -LiteralPath $dir;$attempt++){
  $actual=(Resolve-Path -LiteralPath $dir).Path
  if($actual -ne $dir -or !$actual.StartsWith($prefix) -or (Get-Item -LiteralPath $dir).LinkType){throw 'Unexpected audit directory'}
  try{Remove-Item -LiteralPath $dir -Recurse -Force;break}
  catch{if($attempt -ge 10){throw};Start-Sleep -Milliseconds 400}
 }
}
