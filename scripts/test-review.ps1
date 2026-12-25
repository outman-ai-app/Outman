# Only use an isolated workspace with synthetic, previously stored reports.
function Test-ReviewTimeline {
 . "$PSScriptRoot/test-layout.ps1"
 node "$root/tests/fixtures/activity.mjs" $testId --review
 if($LASTEXITCODE){throw 'Could not prepare review fixture'}
 Open-TestWindow -Local
 Set-DemoSize 1380 770
 Press-Control Options
 Press-Control Pref0
 Press-Control SetDark
 Press-Control Done
 Press-Control Checks
 $null=Wait-Control ReviewTurn1
 Wait-Evidence '已退回修改'
 Wait-Evidence '等待人工验收'
 Save-LayoutShot review-dark
 if(Find-Control ReviewRequest1){throw 'Short request unnecessarily truncated'}
 $null=Wait-Control ReviewRequest2
 $title=Wait-Control ReviewTurn2
 $scale=[DemoLayout]::GetDpiForWindow($proc.MainWindowHandle)/96.0
 if($title.Current.BoundingRectangle.Height -gt 56*$scale){throw 'Request exceeds two lines'}
 $request=$title.Current.Name
 if(!$request.EndsWith('验收要求结束。')){throw 'Accessibility lost original request'}
 Press-Control ReviewRequest2
 $all=Wait-Control ReviewFullText
 if($all.Current.Name -ne $request){throw 'Request text changed'}
 Save-LayoutShot review-full
 Press-Control CloseButton
 Start-Sleep -Milliseconds 400
 Press-Control ReviewDecision2
 Wait-Evidence '取消请求和切换项目'
 Press-Control CloseButton
 Start-Sleep -Milliseconds 400
 Press-Control Theme
 Wait-Evidence '人工核验\s+0 / 3'
 Save-LayoutShot review-light
 Set-DemoSize 850 640
 Press-Control Checks
 Assert-WithinWindow ReviewTurn1
 $null=Wait-Control ReviewRequest2
 Save-LayoutShot review-narrow
 Press-Control ReviewTurn1
 Wait-Evidence '入口位于 main.cpp'
 Write-Output 'Review timeline, two-line request, full text, review reason, theme switch, narrow layout and jump passed'
}
