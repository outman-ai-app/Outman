function Test-PaneFocus {
 . "$PSScriptRoot/test-layout.ps1"
 # Hold one request at the loopback listener in a private copy. The production
 # handler still processes the original request and sends the real response.
 $copy=Join-Path $dir 'client'
 $null=New-Item -ItemType Directory -Path $copy -Force
 Get-ChildItem -LiteralPath (Split-Path $Executable) -Exclude '*.obj' | Copy-Item -Destination $copy -Recurse
 $script:Executable=Join-Path $copy (Split-Path -Leaf $Executable)
 Add-Content -LiteralPath "$copy/service/boot.mjs" -Value @'

import {existsSync, unlinkSync, writeFileSync} from "node:fs";
const flag = name => new URL("./" + name, import.meta.url);
listener = (req, res) => {
  const route = req.url.match(/^\/api\/v1\/tasks\/[^/]+\/(terminal|runs)$/)?.[1];
  if (!route || !existsSync(flag("hold-" + route))) return handle(req, res);
  unlinkSync(flag("hold-" + route));
  writeFileSync(flag("waiting"), "");
  const timer = setInterval(() => {
    if (!existsSync(flag("release"))) return;
    clearInterval(timer);
    unlinkSync(flag("release"));
    unlinkSync(flag("waiting"));
    handle(req, res);
  }, 30);
  res.on("close", () => clearInterval(timer));
};
'@
 function Hold-Action($route,$key){
  $null=New-Item -ItemType File -Path "$copy/service/hold-$route"
  Press-Control $key
  for($n=0;$n -lt 100;$n++){
   if(Test-Path -LiteralPath "$copy/service/waiting"){return}
   Start-Sleep -Milliseconds 50
  }
  throw "Missed $route request"
 }
 function Release-Action {
  $null=New-Item -ItemType File -Path "$copy/service/release"
 }
 function Start-CopyTask($title){
  Press-Control New
  $menu=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
  $menu.Expand()
  (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
  if($menu.Current.ExpandCollapseState -ne 'Collapsed'){$menu.Collapse()}
  (Get-Field Goal).SetValue($title)
  Press-Control Start
  $null=Wait-Control Allow
 }
 Open-TestWindow
 Set-DemoSize 1440 810
 (Get-Field Goal).SetValue('并排核算')
 Press-Control Start
 $null=Wait-Control Repair
 Press-Control Split
 Start-CopyTask '并排审批甲'
 (Get-Field Goal).SetValue('甲草稿')
 Press-Control SwitchPane
 $null=Wait-Control Repair
 (Wait-Control Console).SetFocus()
 Hold-Action terminal Console
 (Wait-Control Goal).SetFocus()
 (Get-Field Goal).SetValue('保留核算草稿')
 Release-Action
 $null=Wait-Control Line
 $stolen=!(Wait-Control Goal).Current.HasKeyboardFocus
 Write-Output "Late terminal took editor focus = $stolen"
 Assert-Goal '^保留核算草稿$'
 (Get-Field Line).SetValue('for /L %i in (1,1,140) do @echo pane-row-%i')
 Press-Control Enter
 try{Wait-Evidence 'pane-row-140'}catch{
  $details=Find-Control Details
  if($details){$text=$details.Current.Name;Write-Output "Terminal stress length=$($text.Length) rows=$([regex]::Matches($text,'pane-row-').Count) tail: $($text.Substring([math]::Max(0,$text.Length-500)))"}
  throw
 }
 Assert-Scroll LogView $true
 (Get-ScrollView LogView).SetScrollPercent(-1,0)
 $null=Wait-Control LogLatest
 (Get-Field Line).SetValue('未执行的核算命令')
 Press-Control Checks
 Hold-Action runs Repair
 Press-Control SwitchPane
 $null=Wait-Control Allow
 Assert-Goal '^甲草稿$'
 (Wait-Control Goal).SetFocus()
 Release-Action
 Wait-Evidence '本轮已完成'
 $target=(Wait-Control SplitTarget).Current.Name
 Write-Output "Target after delayed repair = $target"
 if($target -notmatch '^发送给 · 并排审批甲' -or $stolen){throw 'Late callback changed focus or target'}
 Assert-DemoFocus Goal
 Assert-Goal '^甲草稿$'
 if((Wait-Control BannerBody).Current.Name -notmatch '并排核算'){throw 'Completion belongs to another task'}
 Press-Control NotificationOpen
 $null=Wait-Control Accept
 Assert-Goal '^保留核算草稿$'
 $null=Wait-Control OtherAllow
 Press-Control Console
 if((Get-Field Line).Current.Value -ne '未执行的核算命令'){throw 'Missing terminal draft'}
 $null=Wait-Control LogLatest
 Assert-Scroll LogView $false
 Press-Control LogLatest
 Assert-Scroll LogView $true
 Press-Control SwitchPane
 $null=Wait-Control Allow
 Assert-Goal '^甲草稿$'
 Write-Output 'Late terminal, delayed repair, completion notification and draft restoration passed'
 Press-Control Split
 Press-Control Split
 Start-CopyTask '并排审批乙'
 $null=Wait-Control OtherAllow
 (Get-Field Goal).SetValue('乙草稿')
 Press-Control OtherAllow
 Wait-Evidence '副栏任务 · '
 Press-Control CloseButton
 Start-Sleep -Milliseconds 450
 $null=Wait-Control OtherAllow
 Press-Control OtherDeny
 $null=Wait-Control PrimaryButton
 Press-Control PrimaryButton
 Wait-Evidence '并排审批甲[^\r\n]*待验收'
 $null=Wait-Control Allow
 Assert-Goal '^乙草稿$'
 if(Find-Control OtherAllow){throw 'Denied side request still actionable'}
 Press-Control Allow
 $null=Wait-Control PrimaryButton
 Press-Control PrimaryButton
 $null=Wait-Control Accept
 Assert-Goal '^乙草稿$'
 Press-Control Diff
 Wait-Evidence 'messages.md'
 $null=Wait-Control DiffFile0
 Press-Control SwitchPane
 Assert-Goal '^甲草稿$'
 Press-Control Diff
 Wait-Evidence '工作目录没有变更'
 $writes=@(Get-ChildItem -LiteralPath "$dir/worktrees" -Filter messages.md -File -Recurse)
 if($writes.Count -ne 1){throw 'Wrong number of approved files'}
 Write-Output 'Two simultaneous approvals: cancelled side dialog, denied A and allowed B only'
}
