# Run only with test-ui.ps1 in the isolated temporary profile.
function Test-OpenWorktreeFolder([string]$path) {
 # Match only a new Explorer window for the disposable worktree. Never close a reused window.
 $shell=New-Object -ComObject Shell.Application
 $existing=@($shell.Windows() | ForEach-Object { $_.HWND })
 Invoke-TaskMenuItem TaskMenuFolder '打开工作目录'
 for($i=0;$i -lt 60;$i++){
  foreach($entry in $shell.Windows()){
   if(!$entry.HWND -or $existing -contains $entry.HWND -or $entry.LocationName -ne (Split-Path -Leaf $path)){continue}
   if($entry.Document.Folder.Self.Path -ne $path){continue}
   $handle=$entry.HWND
   if(@($shell.Windows() | Where-Object { $_.HWND -eq $handle }).Count -eq 1 -and $entry.Document.Folder.Self.Path -eq $path){
    $entry.Quit()
    Write-Output 'Explorer opened the exact disposable worktree'
    return
   }
  }
  Start-Sleep -Milliseconds 150
 }
 throw 'Could not verify a new dedicated Explorer window at the worktree path'
}
function Test-WorktreeActions {
 node "$root/tests/fixtures/projects.mjs" $testId
 if($LASTEXITCODE){throw 'Could not prepare temporary Git repositories'}
 Open-TestWindow -Local
 Wait-Evidence '项目 [AB] 的历史'
 $filter=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)
 # The first snapshot can replace the list while UI Automation is selecting a row.
 for($attempt=0;$attempt -lt 8;$attempt++){
  try {
   $row=(Wait-Control Tasks).FindFirst([Windows.Automation.TreeScope]::Descendants,$filter)
   $row.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
   break
  }catch{
   if($attempt -eq 7){throw}
   Start-Sleep -Milliseconds 250
  }
 }
 $null=Wait-Control CurrentAgent
 $cleanedTitle=(Wait-Control Title).Current.Name
 if($cleanedTitle -notmatch '^项目 [AB] 的历史$'){throw "Unexpected task title $cleanedTitle"}
 $otherTitle=if($cleanedTitle -eq '项目 A 的历史'){'项目 B 的历史'}else{'项目 A 的历史'}
 Press-Control Checks
 Press-Control Retry
 $null=Wait-Control Accept
 Press-Control Console
 $null=Wait-Control EndShell
 Invoke-TaskMenuItem TaskMenuArchive '归档任务'
 Wait-Evidence '\[归档\]'
 Invoke-TaskMenuItem TaskMenuCleanup '清理工作目录…'
 Wait-Evidence '此任务的终端仍在运行'
 if(Find-Control PrimaryButton){throw 'Terminal did not block cleanup'}
 $path=(Wait-Control CleanupPath).Current.Name
 if((Split-Path $path) -ne (Resolve-Path "$dir/worktrees").Path -or (Split-Path -Leaf $path) -notmatch '^[a-f0-9-]{36}$'){throw 'Unexpected worktree path'}
 $sample=Join-Path $path 'sample.txt'
 if(!(Test-Path -LiteralPath $sample)){throw 'Archive removed code'}
 Press-Control CloseButton
 Start-Sleep -Milliseconds 450
 Press-Control EndShell
 $null=Wait-Control Accept
 if($OpenWorktreeFolder){Test-OpenWorktreeFolder $path}
 $extra=Join-Path $path 'discard-test-only.txt'
 [IO.File]::WriteAllText($extra,'keep this file')
 Invoke-TaskMenuItem TaskMenuCleanup
 Wait-Evidence '有未提交的修改'
 if(Find-Control PrimaryButton){throw 'Dirty worktree allowed'}
 if([IO.File]::ReadAllText($extra) -ne 'keep this file'){throw 'Local changes lost'}
 Press-Control CloseButton
 Start-Sleep -Milliseconds 450
 Remove-Item -LiteralPath $extra
 Invoke-TaskMenuItem TaskMenuCleanup
 Wait-Evidence '未发现待保存的文件'
 Press-Control CloseButton
 Start-Sleep -Milliseconds 500
 if(!(Test-Path -LiteralPath $sample)){throw 'Cancelled cleanup removed code'}
 Invoke-TaskMenuItem TaskMenuCleanup
 $null=Wait-Control PrimaryButton
 [IO.File]::WriteAllText($extra,'late file')
 Press-Control PrimaryButton
 Wait-Evidence '有未提交的修改'
 if([IO.File]::ReadAllText($extra) -ne 'late file'){throw 'Late writes lost'}
 Press-Control DismissError
 Remove-Item -LiteralPath $extra
 Invoke-TaskMenuItem TaskMenuCleanup
 Press-Control PrimaryButton
 Wait-Evidence '工作目录已清理'
 if((Test-Path -LiteralPath $path) -or @(Get-ChildItem -Directory "$dir/worktrees").Count -ne 1){throw 'Unexpected directories after cleanup'}
 foreach($key in 'Console','ShellTab','Retry','Diff','Send','Repair','Accept'){
  if((Find-Control $key).Current.IsEnabled){throw "Cleaned task offers $key"}
 }
 if(!(Get-Field Goal).Current.IsReadOnly){throw 'Editable cleaned task'}
 Close-TestWindow
 Open-TestWindow -Local
 Wait-Evidence '工作目录已清理'
 Press-Control Checks
 Invoke-TestPicker Export '历史验收.md'
 if((Get-Content -LiteralPath "$dir/历史验收.md" -Raw) -notmatch '工作目录已清理'){throw 'Missing history in export'}
 Invoke-TaskMenuItem TaskMenuArchive '恢复历史记录'
 Wait-Evidence '已清理 · 只读'
 for($i=0;$i -lt 60;$i++){
  $names=($window.FindAll([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.Condition]::TrueCondition)|ForEach-Object {$_.Current.Name}) -join ' '
  if($names -notmatch '\[归档\]'){break}
  Start-Sleep -Milliseconds 150
 }
 if($names -match '\[归档\]|待验收|等待人工验收' -or (Test-Path -LiteralPath $path)){throw 'Restoring history reactivated the task'}
 # The sidebar still shows history. Inspect the actual filtered cards, including their count.
 function Assert-OnlyTask([string]$expected){
  for($i=0;$i -lt 45;$i++){
   $first=Find-Control OverviewTask0
   if($first -and $first.Current.Name -eq $expected -and !(Find-Control OverviewTask1)){return}
   Start-Sleep -Milliseconds 150
  }
  throw "Expected only $expected, got $($first.Current.Name) and $((Find-Control OverviewTask1).Current.Name)"
 }
 Press-Control Overview
 Press-Control Finished
 Assert-OnlyTask $cleanedTitle
 Press-Control Pending
 Assert-OnlyTask $otherTitle
 Press-Control AllTasks
 . "$PSScriptRoot/test-filters.ps1"
 Press-Control TaskFilters
 Select-DemoFilter status '^已清理 · 只读$'
 Press-Control PrimaryButton
 Wait-Evidence '筛选任务  ·  1'
 Assert-OnlyTask $cleanedTitle
 Write-Output 'Archive, terminal guard, untracked and late files, cancel, confirmed removal, read-only restart and export passed'
}
