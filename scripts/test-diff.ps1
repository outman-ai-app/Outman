function Test-DiffReading {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/activity.mjs" $testId --diff
 if($LASTEXITCODE){throw 'Could not prepare diff fixture'}
 function Expand-File([string]$key) {
  $exp=(Wait-Control $key).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  if($exp.Current.ExpandCollapseState -ne 'Expanded'){$exp.Expand()}
 }
 Open-TestWindow -Local
 Set-DemoSize 1380 790
 Press-Control Diff
 $null=Wait-Control DiffMore0
 Wait-Evidence '长行已折叠'
 Wait-Evidence '正文行79'
 if(Find-Control DiffLines1_0){throw 'Collapsed file body was rendered'}
 if(Find-Control DiffFile40){throw 'File pages not deferred'}
 Press-Control DiffMore0
 $null=Wait-Control DiffLines0_80
 Press-Control DiffMore0
 Wait-Evidence '正文行181'
 Press-Control DiffNextFiles
 Expand-File DiffFile42
 Wait-Evidence '二进制文件'
 $log=(Wait-Control LogView).GetCurrentPattern([Windows.Automation.ScrollPattern]::Pattern)
 Start-Sleep -Milliseconds 400
 $log.SetScrollPercent(-1,36)
 Start-Sleep -Milliseconds 450
 function Assert-DiffOffset([string]$step){
  Start-Sleep -Milliseconds 500
  $actual=$log.Current.VerticalScrollPercent
  Write-Output "$step scroll percent $actual"
  if(![double]::IsFinite($actual) -or [math]::Abs($actual-36) -gt 1){throw "Reading position lost at $step"}
 }
 Assert-DiffOffset 'before toggle'
 Press-Control DiffMode
 Wait-Evidence '\+ 正文行181'
 Press-Control DiffMode
 $null=Wait-Control DiffLines0_80
 Assert-DiffOffset 'after raw'
 Press-Control Checks
 $null=Wait-Control ReviewFiles2
 Press-Control Diff
 $null=Wait-Control DiffFile42
 Wait-Evidence '正文行181'
 Assert-DiffOffset 'after checks'
 Write-Output 'Long line, 182 lines, 40+ files, binary and raw toggle passed'
 Expand-File RunFiles1
 $null=Wait-Control RunFile1_46
 Press-Control RunFile1_46
 $null=Wait-Control DiffFetch
 Wait-Evidence '本次预览中未找到文件.*末尾.md'
 Press-Control DiffFetch
 Wait-Evidence '最后一个文件'
 $null=Wait-Control DiffLines46_0
 if(Find-Control DiffFetch){throw 'Complete preview still offers more'}
 Write-Output 'Requested file beyond first server prefix opened'
 Press-Control Checks
 Expand-File ReviewFiles1
 Press-Control ReviewFile1_0
 Wait-Evidence '工作目录已变化'
 Wait-Evidence '本次预览中未找到文件.*已撤回.md'
 if(Find-Control DiffLines0_0){throw 'Missing file opened an unrelated diff'}
 Set-DemoSize 850 640
 Press-Control Checks
 Expand-File ReviewFiles2
 Press-Control ReviewFile2_41
 $null=Wait-Control DiffLines41_0
 Wait-Evidence '示例 41'
 Assert-WithinWindow DiffFile41
 Write-Output 'Historical mismatch, no fallback and narrow file navigation passed'
 # Change the isolated worktree between the initial read and the next request.
 $null=Wait-Control DiffFetch
 $trees=@(Get-ChildItem -LiteralPath (Join-Path $dir 'worktrees') -Directory)
 if($trees.Count -ne 1 -or $trees[0].LinkType -or $trees[0].Name -notmatch '^[a-f0-9-]{36}$'){throw 'Unexpected diff fixture tree'}
 $file=Get-Item -LiteralPath (Join-Path $trees[0].FullName '41.txt')
 if($file.LinkType -or [IO.File]::ReadAllText($file.FullName) -ne '示例 41'){throw 'Unexpected diff fixture content'}
 [IO.File]::WriteAllText($file.FullName,'更新后的文件 41')
 Press-Control DiffFetch
 Wait-Evidence '工作目录已变化'
 Wait-Evidence '更新后的文件 41'
 $null=Wait-Control DiffFetch
 if(Find-Control DiffFile46){throw 'Stale request appended files from a different snapshot'}
 Press-Control DiffFetch
 $null=Wait-Control DiffFile46
 Wait-Evidence '更新后的文件 41'
 if(Find-Control DiffFetch){throw 'Updated snapshot did not finish loading'}
 Write-Output 'Workspace changed mid-read, restarted at the new first page and loaded the remaining files'
}
