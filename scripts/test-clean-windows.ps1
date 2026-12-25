# For a disposable Windows 11 x64 standard user. Does not start Outman.
param([ValidateSet('Baseline','Running','Closed','Native')][string]$Stage='Baseline',
      [ValidateSet('Empty','Created','Restored')][string]$Expected='Empty')
$ErrorActionPreference='Stop'
$os=Get-CimInstance Win32_OperatingSystem
$identity=[Security.Principal.WindowsIdentity]::GetCurrent()
$adminGroup='S-1-5-32-544'
Write-Output "$($os.Caption) $($os.Version) $env:PROCESSOR_ARCHITECTURE user=$env:USERNAME"
if([int]$os.BuildNumber -lt 22000 -or $os.ProductType -ne 1 -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64'){throw 'Expected Windows 11 x64'}
if($identity.Groups.Value -contains $adminGroup -or (Get-LocalGroupMember -SID $adminGroup).SID.Value -contains $identity.User.Value){throw 'Use a standard account'}
$data=Join-Path $env:LOCALAPPDATA 'AgentWorkspace'
$db=Join-Path $data 'workspace.sqlite'
$state=Join-Path $env:TEMP 'Outman-T18-processes.json'
if($Stage -eq 'Baseline'){
 $tools=@(Get-Command node,npm,pnpm,nuxt,devenv,msbuild,cl,git,codex,claude -CommandType Application,ExternalScript -ErrorAction SilentlyContinue)
 $installed=@(Get-ItemProperty 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*','HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*' -ErrorAction SilentlyContinue |
  Where-Object DisplayName -Match '^(Microsoft Visual Studio|Visual Studio (Community|Professional|Enterprise|Build Tools)|Node\.js|Git version|Claude Code|Codex|pnpm|Nuxt)')
 if($tools -or $installed){$tools.Name; $installed.DisplayName; throw 'Development tools detected'}
 if(Test-Path -LiteralPath $data){throw 'Existing application data'}
 if(Get-NetAdapter | Where-Object Status -eq 'Up'){throw 'Disconnect network before offline launch'}
 Write-Output 'Standard user, offline, no Outman profile, no detected Node/npm/pnpm/Nuxt/VS/Git/Codex/Claude'
}elseif($Stage -eq 'Running'){
 $apps=@(Get-CimInstance Win32_Process -Filter "Name='outman.exe'")
 if($apps.Count -ne 1 -or $apps[0].CommandLine -match '--demo|--ui-test'){throw 'Expected one normal Outman process'}
 $app=$apps[0]
 $parent=Get-Process -Id $app.ParentProcessId
 $dir=Split-Path $app.ExecutablePath
 Write-Output "Parent=$($parent.Name) path=$dir"
 if($parent.Name -ne 'explorer' -or $dir -notmatch '[\u4e00-\u9fff]' -or $dir -notmatch ' '){throw 'Check Explorer launch and path'}
 $window=Get-Process -Id $app.ProcessId
 if(!$window.MainWindowHandle.ToInt64() -or $window.Modules.FileName -notcontains "$dir\Microsoft.ui.xaml.dll"){throw 'Check window and WinUI'}
 $server=@(Get-CimInstance Win32_Process -Filter "Name='node.exe' AND ParentProcessId=$($app.ProcessId)")
 if($server.Count -ne 1 -or $server[0].ExecutablePath -ne "$dir\service\node.exe"){throw 'Check private runtime'}
 $listen=@(Get-NetTCPConnection -OwningProcess $server[0].ProcessId -State Listen)
 if($listen.Count -ne 1 -or $listen[0].LocalAddress -ne '127.0.0.1'){throw 'Check listener'}
 $port=$listen[0].LocalPort
 $request=[Net.WebRequest]::Create("http://127.0.0.1:$port/api/v1/health")
 $request.Proxy=$null
 $request.AllowAutoRedirect=$false
 $request.Timeout=5000
 try{$response=$request.GetResponse()}catch [Net.WebException]{$response=$_.Exception.Response}
 try{if([int]$response.StatusCode -ne 401){throw 'Expected HTTP 401'}}finally{if($response){$response.Dispose()}}
 if(!(Test-Path -LiteralPath $db -PathType Leaf)){throw 'SQLite missing'}
 @{desktop=$app.ProcessId;service=$server[0].ProcessId;dir=$dir} | ConvertTo-Json | Set-Content -LiteralPath $state -Encoding UTF8
 Write-Output "Private WinUI and Node, 127.0.0.1:$port HTTP 401, SQLite present"
}elseif($Stage -eq 'Closed'){
 $saved=Get-Content -LiteralPath $state -Raw | ConvertFrom-Json
 if(Get-Process -Id $saved.desktop,$saved.service -ErrorAction SilentlyContinue){throw 'Desktop or service still running'}
 $node=Join-Path $saved.dir 'service\node.exe'
 $reference=Join-Path $env:TEMP 'Outman-T18-task.json'
 & $node (Join-Path $PSScriptRoot 'check-clean-task.mjs') $db $Expected $reference
 if($LASTEXITCODE){throw 'SQLite or task worktree check failed'}
 Remove-Item -LiteralPath $state
 Write-Output 'Desktop and Node exited, SQLite quick_check OK'
}else{
 Push-Location -LiteralPath $PSScriptRoot
 try{
  & .\NativeTests.exe --test-credential
  if($LASTEXITCODE){throw "Disposable credential failed: $LASTEXITCODE"}
  Write-Output 'Disposable credential roundtrip and removal OK'
  & .\NativeTests.exe
  if($LASTEXITCODE){throw "Native test failed: $LASTEXITCODE"}
 }finally{Pop-Location}
}
