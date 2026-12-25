# Check UI Automation semantics independently of the manual Windows Narrator run.
function Assert-ReaderButton([string]$id,[string]$name){
 Assert-ReaderLabel $id $name
 $button=Wait-Control $id
 if(!$button.Current.IsKeyboardFocusable -or $button.Current.ControlType -ne [Windows.Automation.ControlType]::Button){
  throw "Inaccessible button $id"
 }
}
function Test-ReaderFlow {
 Open-TestWindow
 Assert-ReaderLabel New '新建会话' 'Ctrl+N'
 Assert-ReaderLabel Search '搜索任务' 'Ctrl+K'
 Assert-ReaderLabel Goal '任务目标'
 if((Wait-Control Goal).Current.HelpText -ne 'Enter 换行，Shift+Enter 发送'){throw 'Missing composer key hints'}
 Assert-ReaderLabel Start '开始' 'Shift+Enter'
 (Get-Field Goal).SetValue('键盘审批测试')
 $picker=(Wait-Control Agent).GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern)
 $picker.Expand()
 (Wait-Control 'B · 文案' -ByName).GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
 if($picker.Current.ExpandCollapseState -ne 'Collapsed'){$picker.Collapse()}
 Press-Control Start
 Wait-Evidence '写入 messages.md'
 Assert-ReaderButton Allow '允许一次'
 Assert-ReaderButton Deny '拒绝'
 Assert-ReaderLabel Stop '停止' 'Ctrl+Shift+F6'
 (Wait-Control Allow).SetFocus()
 Assert-DemoFocus Allow
 Press-Key 13
 Wait-Evidence '剩余时间'
 Assert-ReaderButton PrimaryButton '允许一次'
 Assert-ReaderButton CloseButton '取消'
 $null=Wait-Control '允许这次操作？' -ByName
 Assert-DemoFocus CloseButton
 Press-Key 13
 $null=Wait-Control Deny
 if(Find-Control PrimaryButton){throw 'Enter did not dismiss confirmation'}
 Assert-DemoFocus Allow
 Press-Key 9
 Assert-DemoFocus Deny
 Press-Key 13
 Wait-Evidence '已拒绝'
 $null=Wait-Control Accept
 Press-Control Diff
 Wait-Evidence '工作目录没有变更'
 Write-Output 'T20 UIA labels, keyboard approval, default cancel, focus return, Tab to deny and clean worktree'
}
