param(
 [switch]$HistoryOnly,[switch]$DiffOnly,[switch]$PaneFocusOnly,[switch]$ScheduleNoticeOnly,
 [string]$Configuration='Debug',[string]$Executable,
 [switch]$ApprovalTimeout,[switch]$ChatOnly,[switch]$TrustOnly,[switch]$ActivityOnly,[switch]$ReviewOnly,[switch]$UsageOnly,[switch]$WaiverOnly,[switch]$StopChecksOnly,[switch]$TooltipOnly,[switch]$WorktreeOnly,[switch]$OpenWorktreeFolder,
 [switch]$ParallelOnly,[switch]$TerminalScreenOnly,[switch]$PaneDraftsOnly,[switch]$GeneralOnly,[switch]$ThemeOnly,[switch]$NotificationOnly,[switch]$NotificationMouse,[switch]$WorkspaceOnly,[switch]$ChannelsOnly,[switch]$RunsOnly,[switch]$ScheduleOnly,
 [switch]$RunScreenshots,[switch]$CredentialSmoke,[switch]$ScheduleSmoke,[switch]$AllowPaidCodeProxy,[switch]$ClaudeSmoke,[switch]$AllowPaidClaudeCodeProxy,
 [switch]$StreamOnly,[switch]$ListsOnly,[switch]$ProjectsOnly,[switch]$ChecksOnly,[switch]$InboxOnly,[switch]$CrossInboxOnly,[switch]$PreparationOnly,[switch]$FiltersOnly,
 [switch]$TrayOnly,[switch]$TrayMouse,[switch]$LayoutOnly,[switch]$Chords,[switch]$Screenshots,
 [switch]$DisplayOnly,[switch]$ReaderOnly,[switch]$LongApprovalOnly,[switch]$CrossDisplay,[switch]$DragTitle,[ValidateRange(1,960)][int]$ExpectedDpi,
 [ValidateRange(0,300)][int]$DisplayPause,[ValidateRange(0,1440)][int]$SoakMinutes
)
$ErrorActionPreference='Stop'
if($ScheduleSmoke){
 if($AllowPaidCodeProxy -or $ClaudeSmoke -or $AllowPaidClaudeCodeProxy -or $ChatOnly){throw 'Schedule smoke only supports the local fixture'}
 $CredentialSmoke=$true
}
if(($CrossDisplay -or $DragTitle -or $ExpectedDpi -or $DisplayPause -or $SoakMinutes) -and !$DisplayOnly){throw 'Display options require -DisplayOnly'}
if($OpenWorktreeFolder -and !$WorktreeOnly){throw 'Folder test requires -WorktreeOnly'}
if($TrayMouse -and !$TrayOnly){throw 'Use -TrayMouse with -TrayOnly'}
if($NotificationMouse -and !$NotificationOnly){throw 'Use -NotificationMouse with -NotificationOnly'}
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
. "$PSScriptRoot/test-picker.ps1"
. "$PSScriptRoot/test-input.ps1"
$root=Split-Path $PSScriptRoot
if(!$Executable){$Executable="$root/apps/windows/x64/$Configuration/outman.exe"}
$Executable=(Resolve-Path -LiteralPath $Executable).Path
$testId=[guid]::NewGuid().ToString('N')
$dir=Join-Path ([IO.Path]::GetTempPath()) "AW-UI-$testId"
function Open-TestWindow([string]$status='就绪',[switch]$Local,[switch]$Compact) {
 $arguments=@("--ui-test=$testId")
 if(!$Local){$arguments=@('--demo')+$arguments}
 if($ClaudeSmoke){$arguments+='--allow-saved-test-credentials'}
 if($ClaudeSmoke){$arguments+='--allow-saved-test-credentials'}
 if($CredentialSmoke){
  if(!$Local -or !$smokeProfile){throw 'Missing disposable local profile'}
  $argsForTest=@{Environment=@{LOCALAPPDATA=$smokeProfile;USERPROFILE=$smokeProfile;HOME=$smokeProfile;CODEX_HOME=(Join-Path $smokeProfile ".codex")};WorkingDirectory=$smokeProfile}
  if(!$AllowPaidCodeProxy){$argsForTest.ArgumentList=$arguments}
  $script:proc=Start-Process -FilePath $Executable @argsForTest -PassThru -WindowStyle Hidden
}elseif($ScheduleOnly -or $ScheduleNoticeOnly){
  $gitPath=(Get-Command git -ErrorAction Stop).Source
  $testPath=(Split-Path -Parent $gitPath)+';'+(Join-Path $env:SystemRoot 'System32')
  $testEnv=@{LOCALAPPDATA=$dir;APPDATA=$dir;USERPROFILE=$dir;HOME=$dir;CODEX_HOME=(Join-Path $dir 'codex-home');CLAUDE_CONFIG_DIR=(Join-Path $dir 'claude-home');Path=$testPath}
  $script:proc=Start-Process -FilePath $Executable -ArgumentList $arguments -Environment $testEnv -PassThru -WindowStyle Hidden
 }elseif($UsageOnly){
  $envForTest=@{CODEX_HOME=(Join-Path $dir 'codex-home');CLAUDE_CONFIG_DIR=(Join-Path $dir 'claude-home');USERPROFILE=$dir;HOME=$dir}
  $script:proc=Start-Process -FilePath $Executable -ArgumentList $arguments -Environment $envForTest -PassThru -WindowStyle Hidden
 }else{
  $script:proc=Start-Process -FilePath $Executable -ArgumentList $arguments -PassThru -WindowStyle Hidden
 }
 for($i=0;$i -lt 100;$i++){
  $proc.Refresh();if($proc.HasExited){throw "Startup exit $($proc.ExitCode)"}
  if($proc.MainWindowHandle -ne 0){break};Start-Sleep -Milliseconds 200
 }
 if(!$proc.MainWindowHandle){throw 'No window'}
 $script:window=[Windows.Automation.AutomationElement]::FromHandle($proc.MainWindowHandle)
 if($Compact){
  $null=Wait-Control Sidebar
  if(!(Find-Control Schedule)){Press-Control Sidebar}
 }
 $null=Wait-Control $status -ByName
}
function Close-TestWindow {
 if(!$proc -or $proc.HasExited){return}
 $null=$proc.CloseMainWindow()
 if(!$proc.WaitForExit(12000)){$proc.Kill();throw 'Test window did not close after graceful service shutdown'}
 if($proc.ExitCode -ne 0){throw "Window exited abnormally during shutdown: $($proc.ExitCode)"}
}
function Stop-TestService {
 $node=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($proc.Id) AND Name='node.exe'"|Where-Object ExecutablePath -eq (Join-Path (Split-Path $Executable) 'service/node.exe')
 if(!$node -or @($node).Count -ne 1){throw 'Expected one test service'}
 Stop-Process -Id $node.ProcessId -Force
}
function Find-Control([string]$key,[switch]$ByName){
 $prop=if($ByName){[Windows.Automation.AutomationElement]::NameProperty}else{[Windows.Automation.AutomationElement]::AutomationIdProperty}
 $filter=[Windows.Automation.PropertyCondition]::new($prop,$key)
 $window.FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
}
function Wait-Control([string]$key,[switch]$ByName){
 for($i=0;$i -lt 120;$i++){
  if($proc.HasExited){throw "Exited $($proc.ExitCode)"}
  $item=Find-Control $key -ByName:$ByName
  if($item -and $item.Current.IsEnabled){return $item}
  Start-Sleep -Milliseconds 250
 };throw "Timeout $key"
}
function Select-Setting([string]$id,[string]$option){
 $picker=(Wait-Control $id).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 $entry=Wait-Control $option -ByName
 $entry.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 Start-Sleep -Milliseconds 220
}
function Press-Control([string]$key){
 $b=Wait-Control $key
 try{$b.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()}catch{throw "Cannot invoke $key. $($_.Exception.Message)"}
}
function Invoke-TaskMenuItem([string]$key,[string]$label=''){
 # WinUI dismisses a flyout when the desktop focus changes. Only retry
 # opening the menu. Never repeat an action that could change task state.
 for($attempt=0;$attempt -lt 3;$attempt++){
  if(!(Find-Control $key)){
   $more=Wait-Control More
   $more.SetFocus()
   Press-Control More
  }
  for($i=0;$i -lt 20;$i++){
   $item=Find-Control $key
   if($item -and $item.Current.IsEnabled){
    if($label -and $item.Current.Name -ne $label){throw "Unexpected menu item $($item.Current.Name)"}
    $item.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    return
   }
   Start-Sleep -Milliseconds 100
  }
 }
 throw "Task menu did not expose $key"
}
function Get-Field([string]$key){
 (Wait-Control $key).GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern)
}
function Assert-Goal([string]$pattern){
 $field=Get-Field Goal
 for($i=0;$i -lt 20;$i++){
  if($field.Current.Value -match $pattern){return}
  Start-Sleep -Milliseconds 100
 }
 throw "Unexpected goal $($field.Current.Value)"
}
function Assert-WithinWindow([string]$key){
 $button=Wait-Control $key
 for($i=0;$i -lt 40;$i++){
  if($proc.HasExited){throw "Window exited $($proc.ExitCode) during $key layout"}
  if($window.Current.BoundingRectangle.IsEmpty -or $window.Current.BoundingRectangle.Width -le 0){
   $proc.Refresh()
   if(!$proc.MainWindowHandle){Start-Sleep -Milliseconds 150;continue}
   $script:window=[Windows.Automation.AutomationElement]::FromHandle($proc.MainWindowHandle)
   $pattern=$window.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern)
   if($pattern.Current.WindowVisualState -eq 'Minimized'){
    $pattern.SetWindowVisualState([Windows.Automation.WindowVisualState]::Normal)
   }
   $button=Wait-Control $key
  }
  $bounds=$button.Current.BoundingRectangle
  $frame=$window.Current.BoundingRectangle
  if(!$bounds.IsEmpty -and $bounds.Width -gt 0 -and $bounds.Left -ge $frame.Left -and $bounds.Right -le $frame.Right -and $bounds.Top -ge $frame.Top -and $bounds.Bottom -le $frame.Bottom){return}
  Start-Sleep -Milliseconds 150
 }
 throw "Control $key outside window $frame at $bounds"
}
function Wait-Evidence([string]$pattern){
 for($i=0;$i -lt 100;$i++){
  if($proc.HasExited){throw "Window exited $($proc.ExitCode) while waiting for $pattern"}
  try{$texts=$window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name}}catch{Start-Sleep -Milliseconds 150;continue}
  if(($texts -join ' ') -match $pattern){return};Start-Sleep -Milliseconds 250
 }
 if($pattern -eq 'USD 0\.850000' -and $window){
  try{$visible=@($window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name}|Where-Object {$_ -match 'USD|预算|费用|0\.\d{6}|85%'}); Write-Output ("Budget evidence visible: " + ($visible -join ' | '))}catch{Write-Output "Budget evidence snapshot failed: $($_.Exception.Message)"}
 }
 throw "Missing evidence $pattern"
}
if($ClaudeSmoke){
 if(!$AllowPaidClaudeCodeProxy){throw 'Paid Claude testing requires -AllowPaidClaudeCodeProxy'}
 . "$PSScriptRoot/test-live.ps1"
 . "$PSScriptRoot/test-claude-smoke.ps1"
 Test-ClaudeSmoke
 return
}
if($AllowPaidClaudeCodeProxy -and !$ClaudeSmoke){throw 'Claude model testing requires -ClaudeSmoke'}
if($AllowPaidCodeProxy -and !$CredentialSmoke){throw 'Paid testing requires -CredentialSmoke'}
if($CredentialSmoke){
 . "$PSScriptRoot/test-live.ps1"
 . "$PSScriptRoot/test-credential.ps1"
 Test-CredentialFlow
 return
}
$interactive=$GeneralOnly -or $ThemeOnly -or $NotificationOnly -or $PaneDraftsOnly -or $UsageOnly -or $WaiverOnly -or $StopChecksOnly -or $CrossInboxOnly -or $InboxOnly -or $PreparationOnly -or $WorktreeOnly -or $ParallelOnly -or $TooltipOnly -or $ReviewOnly -or $ActivityOnly -or $TrustOnly -or $ChatOnly -or $RunsOnly -or $ScheduleOnly -or
 $TrayOnly -or $TerminalScreenOnly -or $LayoutOnly -or $ReaderOnly -or $LongApprovalOnly -or $DisplayOnly -or $ChannelsOnly -or $ChecksOnly -or $FiltersOnly
$interactive=$interactive -or $HistoryOnly -or $DiffOnly -or $PaneFocusOnly -or $ScheduleNoticeOnly
if($interactive -or $StreamOnly -or $ListsOnly -or $ProjectsOnly){
 . "$PSScriptRoot/test-live.ps1"
 try{
  if($PaneFocusOnly){
   . "$PSScriptRoot/test-pane-focus.ps1"
   Test-PaneFocus
  }elseif($DiffOnly){
   . "$PSScriptRoot/test-diff.ps1"
   Test-DiffReading
  }elseif($HistoryOnly){
   Test-ThreadHistory
  }elseif($GeneralOnly){
   . "$PSScriptRoot/test-general.ps1"
   Test-General
  }elseif($ThemeOnly){
   . "$PSScriptRoot/test-theme.ps1"
   Test-ThemeSwitching
  }elseif($NotificationOnly){
   . "$PSScriptRoot/test-notifications.ps1"
   Test-Notifications
  }elseif($PaneDraftsOnly){
   . "$PSScriptRoot/test-pane-drafts.ps1"
   Test-PaneDrafts
  }elseif($WorktreeOnly){
   . "$PSScriptRoot/test-worktree.ps1"
   Test-WorktreeActions
  }elseif($TooltipOnly){
   . "$PSScriptRoot/test-layout.ps1"
   . "$PSScriptRoot/test-tooltip.ps1"
   Test-WindowTooltip
  }elseif($UsageOnly){
   . "$PSScriptRoot/test-usage.ps1"
   Test-UsageDashboard
  }elseif($ScheduleNoticeOnly){
   . "$PSScriptRoot/test-schedule.ps1"
   Test-ScheduleNotice
  }elseif($ScheduleOnly){
   . "$PSScriptRoot/test-schedule.ps1"
   Test-ScheduledDispatch
  }elseif($WaiverOnly -or $StopChecksOnly){
   . "$PSScriptRoot/test-waiver.ps1"
   Test-ReviewEvidence -Slow:$StopChecksOnly
  }elseif($ReviewOnly){
   . "$PSScriptRoot/test-review.ps1"
   Test-ReviewTimeline
  }elseif($TerminalScreenOnly){. "$PSScriptRoot/test-terminal-screen.ps1";Test-TerminalScreen}elseif($ParallelOnly){. "$PSScriptRoot/test-parallel.ps1";Test-ParallelTasks}elseif($ActivityOnly){Test-ActivityHistory}elseif($TrustOnly){Test-TrustProject}elseif($ChatOnly){Test-PlainChat}elseif($RunsOnly){
   Test-FailedTurn
  }elseif($ProjectsOnly){
   . "$PSScriptRoot/test-schedule.ps1"
   Test-LocalProjects
  }elseif($CrossInboxOnly){
   . "$PSScriptRoot/test-inbox.ps1"
   Test-CrossInbox
  }elseif($InboxOnly){
   . "$PSScriptRoot/test-inbox.ps1"
   Test-Inbox
  }elseif($PreparationOnly){
   . "$PSScriptRoot/test-preparation.ps1"
   Test-ProjectPreparation
  }elseif($ChecksOnly){
   . "$PSScriptRoot/test-checks.ps1"
   Test-ProjectChecks
  }elseif($FiltersOnly){
   . "$PSScriptRoot/test-filters.ps1"
   Test-WorkspaceFilters
  }elseif($LongApprovalOnly){
   . "$PSScriptRoot/test-parallel.ps1"
   Test-LongApproval
  }elseif($ReaderOnly){
   . "$PSScriptRoot/test-layout.ps1"
   . "$PSScriptRoot/test-reader.ps1"
   Test-ReaderFlow
  }elseif($DisplayOnly){
   . "$PSScriptRoot/test-layout.ps1"
   . "$PSScriptRoot/test-display.ps1"
   Test-DemoDisplay
  }elseif($LayoutOnly){
   . "$PSScriptRoot/test-layout.ps1"
   Test-WorkspaceLayout
  }elseif($TrayOnly){
   . "$PSScriptRoot/test-tray.ps1"
   Test-Tray
  }elseif($ChannelsOnly){Test-ChannelEditor}elseif($ListsOnly){Test-LocalLists}else{Test-EventStream}
 }catch{
  if(($NotificationOnly -or $GeneralOnly) -and (Test-Path -LiteralPath "$dir/startup.log")){
   Get-Content -LiteralPath "$dir/startup.log" -Tail 20 | Write-Host
  }
  if($GeneralOnly -and $proc -and !$proc.HasExited){
   foreach($id in 'Status','ConnectionHeading','ErrorText'){
    $item=Find-Control $id
    if($item){Write-Host "$($id): $($item.Current.Name)"}
   }
  }
  if(($interactive -or $StreamOnly) -and $proc -and !$proc.HasExited){
   # WM_CLOSE can hide an active demo or prompt about a draft. Release only the process we started on failure.
   $proc.Kill()
   $null=$proc.WaitForExit(5000)
  }
  throw
 }finally{
  Close-TestWindow
  # The private Node process can release SQLite handles just after WinUI exits.
  for($attempt=0;$attempt -lt 6;$attempt++){
   if(!(Test-Path -LiteralPath $dir)){break}
   if((Resolve-Path -LiteralPath $dir).Path -ne $dir -or (Get-Item -LiteralPath $dir).LinkType){throw 'Unexpected test directory'}
   try{Remove-Item -LiteralPath $dir -Recurse -Force;break}
   catch [System.IO.IOException]{
    if($attempt -eq 5){throw}
    Start-Sleep -Milliseconds 300
   }
  }
 }
 return
}
if(!$WorkspaceOnly){
 & "$PSCommandPath" -Executable $Executable -RunsOnly -Screenshots:$RunScreenshots
 & "$PSCommandPath" -Executable $Executable -ActivityOnly -Screenshots:$RunScreenshots
 & "$PSCommandPath" -Executable $Executable -HistoryOnly
 & "$PSCommandPath" -Executable $Executable -DiffOnly
 & "$PSCommandPath" -Executable $Executable -PaneFocusOnly
 & "$PSCommandPath" -Executable $Executable -ProjectsOnly
 & "$PSCommandPath" -Executable $Executable -ListsOnly
 & "$PSCommandPath" -Executable $Executable -ChannelsOnly
 & "$PSCommandPath" -Executable $Executable -StreamOnly
}
try{
 Open-TestWindow
 Assert-WithinWindow IdeaTest
 Press-Control IdeaExplain;Assert-Goal '请梳理项目目录结构'
 Press-Control IdeaTest;Assert-Goal '(?s)目录结构.*缺少测试'
 Press-Control IdeaDoc;Assert-Goal '(?s)缺少测试.*起草一份项目文档'
 Press-Control ToggleHistory;$null=Wait-Control '展开最近任务' -ByName
 if(Find-Control NoTasks){throw 'Collapsed history still visible'}
 (Get-Field Search).SetValue('无匹配任务');Wait-Evidence '没有匹配的任务'
 $null=Wait-Control '折叠最近任务' -ByName
 (Get-Field Search).SetValue('');Wait-Evidence '暂无任务'
 Assert-Goal '(?s)目录结构.*缺少测试.*起草一份项目文档'
 Write-Output 'UIA quick prompts append to the draft, search reopens collapsed task history'
 (Get-Field Goal).SetValue('   ')
 Start-Sleep -Milliseconds 200
 if((Find-Control Start).Current.IsEnabled){throw 'Blank draft can be sent'}
 (Wait-Control Goal).SetFocus()
 $longDraft='超长草稿'+('文'*16000)
 (Get-Field Goal).SetValue($longDraft)
 Wait-Evidence '16004 / 16000'
 Press-Control Start
 Wait-Evidence '16,000'
 if((Get-Field Goal).Current.Value -ne $longDraft){throw 'Long draft was truncated'}
 Press-Control DismissError
 (Get-Field Goal).SetValue('实现计费逻辑')
 Write-Output 'UIA oversized draft retained without sending'
 Press-Control Overview; Press-Control Board; Press-Control Stat0; Wait-Evidence '已处理完所有待办'
 Press-Control Stat0; Wait-Evidence '这里还没有任务'; Press-Control Pending; Wait-Evidence '已处理完所有待办'
 Press-Control Rows; Press-Control Board; Press-Control EmptyAction; Wait-Evidence '这里还没有任务'
 Press-Control AllTasks; Press-Control Rows
 Press-Control Artifacts
 Set-Content -LiteralPath "$dir/临时 文件.md" -Value 'sample'
 Invoke-TestPicker ImportFile '临时 文件.md';Wait-Evidence '临时 文件.md'
 Press-Control FilesChanges; Wait-Evidence '任务检查后，变更文件会显示在这里'
 if(Find-Control Imported0){throw 'Local file leaked into task changes'}
 Press-Control FilesLocal; $null=Wait-Control Imported0; Press-Control FilesAll
 Press-Control Imported0;$null=Wait-Control CloseButton
 Wait-Evidence ([regex]::Escape((Join-Path $dir '临时 文件.md')))
 Press-Control CloseButton;Start-Sleep -Milliseconds 400
 Press-Control ArtDocument; Assert-Goal '请为当前项目制作文档'
 Press-Control GoBack; $null=Wait-Control ArtSheet; Press-Control GoForward; $null=Wait-Control Start
 Press-Control Schedule; Press-Control AddPlan; Press-Control SavePlan; Wait-Evidence '请填写名称'
 Press-Control CancelPlan; Press-Control EmptyPlan; $null=Wait-Control PlanName
 if(Find-Control Preset0){throw 'Editing a draft should hide examples'}
 Press-Control CancelPlan; Press-Control Preset0
 (Get-Field PlanTime).SetValue('25:00'); Press-Control SavePlan; Wait-Evidence '时间格式'
 (Get-Field PlanTime).SetValue('09:15'); Press-Control SavePlan
 $null=Wait-Control '周一 1 份草稿' -ByName; $null=Wait-Control '周日 0 份草稿' -ByName
 Press-Control WeekDay6; Wait-Evidence '这一天没有草稿'
 if(Find-Control EditPlan0){throw 'Weekday draft visible on Sunday'}
 Press-Control WeekReset; $null=Wait-Control EditPlan0
 Press-Control WeekDay0; Press-Control EditPlan0
 if((Get-Field PlanTime).Current.Value -ne '09:15'){throw 'Draft time lost after filtering'}
 Press-Control CancelPlan
 Press-Control RemovePlan0;Press-Control CloseButton;Start-Sleep -Milliseconds 400
 $null=Wait-Control EditPlan0
 Press-Control RemovePlan0;Press-Control PrimaryButton;$null=Wait-Control EmptyPlan
 Write-Output 'UIA file picker, cancel and confirm draft removal'
 Press-Control Market; (Get-Field MarketSearch).SetValue('不存在的模板');Wait-Evidence '没有找到相关模板'
 Press-Control ResetMarket; $null=Wait-Control Template0
 if((Get-Field MarketSearch).Current.Value){throw 'Market query was not cleared'}
 Press-Control SaveTemplate1; Press-Control Saved; $null=Wait-Control Template1
 if(Find-Control Template0){throw 'Unsaved card visible in favorites'}
 Press-Control Template1; $null=Wait-Control ApplyTemplate; Press-Control SaveTemplate1
 Wait-Evidence '暂无收藏的模板'
 if(Find-Control ApplyTemplate){throw 'Removed favorite still has a detail panel'}
 Press-Control ResetMarket; Press-Control Template0; Press-Control Favorite; Press-Control Saved
 Press-Control Template0; Press-Control ApplyTemplate; Assert-Goal '(?s)请为当前项目制作文档.*请审阅当前分支的变更'
 (Get-Field Goal).SetValue('实现计费逻辑')
 Write-Output 'UIA navigation, board filters, artifact prompt, schedule validation, drafts and favorites'
 Press-Control Options; (Get-ScrollView Settings).SetScrollPercent(-1,100); Assert-WithinWindow SetSystem; Assert-WithinWindow Done; (Get-ScrollView Settings).SetScrollPercent(-1,0)
 Press-Control Pref1; Wait-Evidence '项目与检查'
 Press-Control Pref2; Wait-Evidence '计费与文案示例'
 Press-Control Pref3; Wait-Evidence '请先打开一个任务'
 Press-Control Pref0; Select-Setting UiLanguage English;Wait-Evidence 'Appearance';Select-Setting UiLanguage 简体中文;Wait-Evidence '工作区外观'; Press-Control SetDark; Press-Control SetLight;Press-Control Done;Press-Control Language;$null=Wait-Control 'Refresh' -ByName;Press-Control Language;Press-Control Theme;Press-Control Theme
 Press-Control Start;Wait-Evidence 'exit 1';Wait-Evidence '检查未通过'
 Test-TerminalNavigation
 $null=Wait-Control CopyCode0
 Press-Control FoldCode0;Wait-Evidence '展开 '
 if(Find-Control WrapCode0){throw 'Wrap shown for a folded block'}
 Press-Control FoldCode0; $null=Wait-Control WrapCode0
 Press-Control WrapCode0;Wait-Evidence '自动换行'
 Press-Control WrapCode0;Wait-Evidence '取消换行'
 Write-Output 'UIA code wrapping and language selection'
 (Wait-Control RunFiles0).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
 Wait-Evidence 'billing.test.mjs'
 Press-Control RunDiff;Wait-Evidence '文件变更'
 $null=Wait-Control DiffFile0
 $second=(Wait-Control DiffFile1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $second.Expand()
 if($second.Current.ExpandCollapseState -ne 'Expanded'){throw 'File did not expand'}
 $second.Collapse()
 Press-Control DiffMode; Wait-Evidence '\+\+\+ billing\.mjs'; Press-Control DiffMode
 $null=Wait-Control DiffFile0
 Press-Control RunChecks0
 $logPanel=(Wait-Control CheckLog1_1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($logPanel.Current.ExpandCollapseState -ne 'Expanded'){throw 'Check details did not open the failing output'}
 Wait-Evidence 'ERR_ASSERTION'
 $logPanel.Collapse()
 Write-Output 'UIA file expansion and raw diff toggle'
 Press-Control Repair;Wait-Evidence '(?s)exit 1.*exit 0';Wait-Evidence '检查通过'
 $null=Wait-Control CopyCode1;Wait-Evidence 'output\*5'
 Press-Control RunChecks0
 Wait-Evidence 'ERR_ASSERTION'
 $firstLog=(Wait-Control CheckLog1_1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $secondLog=(Wait-Control CheckLog2_1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($firstLog.Current.ExpandCollapseState -ne 'Expanded' -or $secondLog.Current.ExpandCollapseState -ne 'Collapsed'){throw 'Wrong report opened after repair'}
 $firstLog.Collapse()
 Write-Output 'T14 T17 earlier failed check opens after repair without expanding successful output'
 (Get-Field Goal).SetValue("返回会话保留草稿`n第二行`n第三行`n第四行`n第五行")
 # Reading an earlier report now preserves the scroll position. The budget notice is at the tail.
 # UIA SetValue returns before WinUI finishes resizing the multiline composer.
 # Wait for either the tail or its navigation button after layout.
 Assert-Goal '(?s)返回会话保留草稿.*第五行'
 for($frame=0;$frame -lt 60;$frame++){
  $position=(Get-ScrollView Flow).Current.VerticalScrollPercent
  if($position -gt 98){break}
  if(Find-Control Latest){Press-Control Latest;break}
  Start-Sleep -Milliseconds 100
 }
 Write-Output "After opening first report, before jumping to latest: $position%"
 Assert-Scroll Flow $true
 Assert-WithinWindow ReviewLimit
 Press-Control ReviewLimit;Wait-Evidence 'USD 1\.000000';Wait-Evidence 'USD 0\.850000';Wait-Evidence '85%'
 (Get-Field Seconds).SetValue('86401');Wait-Evidence '86400'
 if((Find-Control Budget).Current.IsEnabled){throw 'Invalid time limit can be submitted'}
 (Get-Field Seconds).SetValue('60')
 (Get-Field Cap).SetValue('0.5');Wait-Evidence '预算请填写正整数'
 if((Find-Control Budget).Current.IsEnabled){throw 'Invalid cap can be submitted'}
 (Get-Field Cap).SetValue('1250000');Wait-Evidence 'USD 1\.250000'
 (Get-Field Cap).SetValue(''); (Get-Field Seconds).SetValue('')
 Press-Control Done
 Assert-Goal '(?s)返回会话保留草稿.*第五行'
 (Get-Field Goal).SetValue('')
 Write-Output 'UIA budget shortcut and multiline draft retained on return'
 Write-Output 'UIA settings bounds, agent availability, linked code, changed files and check history'
 Invoke-TaskMenuItem TaskMenuRename;$null=Wait-Control TaskName;Press-Control Done
 Invoke-TaskMenuItem TaskMenuArchive;Wait-Evidence '\[归档\]'
 Invoke-TaskMenuItem TaskMenuArchive '恢复任务'
 $null=Wait-Control Accept
 Press-Control Inbox; Press-Control Board; $null=Wait-Control OverviewTask0
 $null=Wait-Control LanePending
 if(Find-Control LaneActive){throw 'Filtered board still contains active lane'}
 Press-Control Rows; Press-Control OverviewTask0; $null=Wait-Control Accept
 Press-Control Artifacts; Press-Control FilesLocal; $null=Wait-Control Imported0
 if(Find-Control ArtifactFile0){throw 'Task change leaked into local files'}
 Press-Control FilesChanges; $null=Wait-Control ArtifactFile0
 if(Find-Control Imported0){throw 'Local file leaked into changes'}
 Press-Control FilesAll; $null=Wait-Control Imported0
 if((Wait-Control ArtifactFile1).Current.Name -notmatch '^billing\.test\.mjs .*未跟踪'){throw 'Unexpected artifact name'}
 Press-Control ArtifactFile1; Wait-Evidence '文件变更'
 $target=(Wait-Control DiffFile1).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 if($target.Current.ExpandCollapseState -ne 'Expanded'){throw 'Wrong file opened from artifacts'}
 Press-Control New; (Get-Field Goal).SetValue('切换后保留草稿')
 Press-Control GoBack; $null=Wait-Control Accept; Press-Control GoForward; Assert-Goal '切换后保留草稿'
 Press-Control GoBack; $null=Wait-Control Accept
 Write-Output 'UIA inbox task, artifact changes and session history'
 Press-Control Usage;Wait-Evidence '0\.850000';Press-Control Day;Wait-Evidence '每小时用量'
 Press-Control ByModel;Press-Control ByProject;Press-Control AnyTime;Press-Control Week;Wait-Evidence '0\.850000'
 Invoke-TestPicker ExportUsage '用量 明细.csv'
 $rows=Import-Csv -LiteralPath "$dir/用量 明细.csv"
 if(@($rows).Count -lt 2 -or ($rows|Measure-Object -Property microUSD -Sum).Sum -ne 850000){throw 'CSV amount mismatch'}
 Press-Control GoBack;Press-Control Checks;Press-Control Accept;Press-Control PrimaryButton;Wait-Evidence '人工已通过'
 Write-Output 'T03 T14 T17 UIA checks 1 and 0, usage, approval, theme and language'
 Invoke-TestPicker Export '验收 报告.md'
 if((Get-Content -LiteralPath "$dir/验收 报告.md" -Raw) -notmatch 'node --test'){throw 'Missing checks in report'}
 Write-Output 'UIA task menu, archive and restore, CSV amounts and Markdown evidence'
 (Get-Field Goal).SetValue("保留这条草稿`n不要自动发送")
 # A narrow window hides navigation when the details pane opens.
 if(!(Find-Control Search)){Press-Control Sidebar; $null=Wait-Control Search}
 Press-Control Sidebar
 for($i=0;$i -lt 40 -and (Find-Control Search);$i++){Start-Sleep -Milliseconds 50}
 if(Find-Control Search){throw 'Sidebar was not collapsed before disconnect'}
 Stop-TestService
 Assert-WithinWindow Reconnect
 Wait-Evidence '不会自动重发消息'
 if((Find-Control Send).Current.IsEnabled -or (Find-Control Export).Current.IsEnabled){throw 'Offline controls still active'}
 Assert-Goal '(?s)保留这条草稿.*不要自动发送'
 Press-Control Reconnect
 $null=Wait-Control Send
 if(Find-Control Search){throw 'Reconnect changed collapsed sidebar'}
 Press-Control Sidebar
 $null=Wait-Control '就绪' -ByName;Wait-Evidence '人工已通过'
 Assert-Goal '(?s)保留这条草稿.*不要自动发送'
 Close-TestWindow;Open-TestWindow;Wait-Evidence '(?s)exit 1.*exit 0';Wait-Evidence '人工已通过';$null=Wait-Control CopyCode1;Wait-Evidence 'output\*5'
 if(@(Get-ChildItem "$dir/evidence" -File).Count -ne 2){throw 'Evidence count changed'}
 Write-Output 'T16 T19 UIA service crash, reconnect and reopen preserved exactly two checks'
 $longText="请继续检查计费规则`n"+("长消息滚动测试 — 这是保留中文的独立行。🚀`n"*160)+'消息末行'
 (Get-Field Goal).SetValue($longText)
 Press-Control Send; Wait-Evidence '请继续检查计费规则'
 Wait-Evidence '任务预算已达上限';Wait-Evidence '已达预算上限'
 Wait-Evidence '消息末行'
 Assert-Scroll Flow $true
 (Get-ScrollView Flow).SetScrollPercent(-1,0)
 $null=Wait-Control Latest
 Press-Control Refresh;Start-Sleep -Milliseconds 500
 Assert-Scroll Flow $false
 Press-Control Latest
 Assert-Scroll Flow $true
 $null=Wait-Control CopyCode2
 Close-TestWindow; Open-TestWindow
 Wait-Evidence '请继续检查计费规则';Wait-Evidence '已达预算上限';$null=Wait-Control CopyCode2
 # Demo ledger in microUSD: initial 800000, repair 50000, follow-up 800000.
 Press-Control ReviewLimit;Wait-Evidence 'USD 1\.000000';Wait-Evidence 'USD 1\.650000';Wait-Evidence '165%'
 (Get-Field Cap).SetValue('2000000');Wait-Evidence 'USD 2\.000000'
 (Get-Field Seconds).SetValue('120');Press-Control Budget;Wait-Evidence '预算设置已保存'
 Wait-Evidence '82%';Wait-Evidence '120 s';Press-Control Done
 Press-Control Options;Press-Control Pref3;Wait-Evidence 'USD 2\.000000';Wait-Evidence '82%';Press-Control Done
 Write-Output 'UIA invalid limits, conversion, saved limit and refreshed spend'
 Write-Output 'UIA follow-up, budget limit and three turns restored'
 Press-Control Options;Press-Control WrapOff;Press-Control MotionOff;Press-Control SetDark;Select-Setting UiLanguage English;Wait-Evidence 'Appearance'
 Close-TestWindow
 $pref=Get-Content "$dir/window.json" -Raw|ConvertFrom-Json
 if($pref.wrapCode -ne $false -or $pref.pageMotion -ne $false){throw 'Wrap or motion preference not saved'}
 if($pref.theme -ne 'dark' -or $pref.language -ne 'en-US' -or $pref.width -lt 480){throw 'Incorrect saved preferences'}
 Open-TestWindow 'Ready'
 Press-Control Overview
 if((Wait-Control ActiveFilter).Current.Name -ne 'Active'){throw 'Active filter was not localized'}
 Press-Control ActiveFilter;Wait-Evidence 'No tasks here yet'
 Press-Control Market; (Get-Field MarketSearch).SetValue('CODE REVIEW')
 Wait-Evidence 'Templates\s+1\b'
 if(Find-Control Template1){throw 'Market search did not narrow the results'}
 Press-Control Template0
 $null=Wait-Control ApplyTemplate
 Wait-Evidence 'Review the changes on this branch'
 Press-Control Schedule;Press-Control Preset0
 if((Get-Field PlanName).Current.Value -ne 'Morning brief'){throw 'Wrong language for preset'}
 Press-Control CancelPlan; Press-Control Usage; Press-Control Day;Wait-Evidence 'Hourly usage'
 Press-Control Options; Wait-Evidence 'Toggle sidebar'
 Press-Control WrapOn;Press-Control MotionSystem;Press-Control SetSystem;Press-Control Sidebar;Close-TestWindow
 $pref=Get-Content "$dir/window.json" -Raw|ConvertFrom-Json
 if(!$pref.wrapCode -or !$pref.pageMotion){throw 'Did not restore wrap and motion'}
 if($pref.sidebar -or $pref.theme -ne 'system'){throw 'Incorrect sidebar or system theme preference'}
 Set-Content -LiteralPath "$dir/window.json" -Value '{invalid'
 Open-TestWindow; $null=Wait-Control Options
 Write-Output 'UIA preferences, English restart, system theme and damaged file fallback'
 Press-Control New
 (Wait-Control Goal).GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).SetValue('编写双语欢迎文案')
 $combo=Wait-Control Agent
 $picker=$combo.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 $choice=Wait-Control 'B · 文案' -ByName
 $choice.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 Press-Control Start
 Wait-Evidence '写入 messages.md'
 $null=Wait-Control Allow
 Press-Control Allow; $null=Wait-Control CloseButton; Wait-Evidence '剩余时间'
 Press-Control CloseButton;Start-Sleep -Milliseconds 400
 $null=Wait-Control Deny
 Press-Control Allow;Press-Control PrimaryButton;Wait-Evidence '已允许一次'
 $null=Wait-Control Accept
 Press-Control Diff; $null=Wait-Control DiffFile0
 Press-Control DiffMode; Wait-Evidence 'Welcome to your workspace'
 Write-Output 'UIA approval cancellation, allow once and file preview'
 Press-Control New
 (Get-Field Goal).SetValue('拒绝这次文案写入')
 Press-Control Start;Wait-Evidence '写入 messages.md';Press-Control Deny
 Wait-Evidence '已拒绝'
 $null=Wait-Control Accept
 Press-Control Diff;Wait-Evidence '工作目录没有变更'
 Write-Output 'UIA denied write left a clean worktree'
 if($ApprovalTimeout){
  Press-Control New
  (Get-Field Goal).SetValue('等待这次文案写入请求过期')
  Press-Control Start;Wait-Evidence '写入 messages.md'
  Press-Control Allow; $null=Wait-Control CloseButton;Wait-Evidence '剩余时间'
  $null=Wait-Control PrimaryButton
  Write-Output 'UIA waiting for the 120-second approval window to expire'
  Start-Sleep -Seconds 121
  Wait-Evidence '请求已失效'
  $confirm=Find-Control PrimaryButton
  if(!$confirm -or $confirm.Current.IsEnabled){throw 'Expected a disabled confirmation after expiry'}
  Press-Control CloseButton
  $null=Wait-Control Accept;Wait-Evidence '已过期'
  Press-Control Diff;Wait-Evidence '工作目录没有变更'
  Write-Output 'UIA expired approval was disabled and left a clean worktree'
 }
 Press-Control New
 (Get-Field Goal).SetValue('审批确认期间断开连接')
 Press-Control Start;Wait-Evidence '写入 messages.md'
 Press-Control Allow;$null=Wait-Control PrimaryButton
 Stop-TestService
 Wait-Evidence '请求已失效'
 $confirm=Find-Control PrimaryButton
 if(!$confirm -or $confirm.Current.IsEnabled){throw 'Expected a disabled confirmation while offline'}
 Press-Control CloseButton
 Press-Control Reconnect;$null=Wait-Control '就绪' -ByName
 Press-Control Diff;Wait-Evidence '工作目录没有变更'
 Write-Output 'UIA approval invalidated on service disconnect and clean after reconnect'
}finally{
 Close-TestWindow
 if((Test-Path -LiteralPath $dir) -and (Resolve-Path -LiteralPath $dir).Path -eq $dir -and !(Get-Item $dir).LinkType){Remove-Item -LiteralPath $dir -Recurse -Force}
}
