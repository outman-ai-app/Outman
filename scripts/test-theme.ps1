function Test-ThemeSwitching {
 . "$PSScriptRoot/test-layout.ps1"
 Open-TestWindow
 Set-DemoSize 1000 800
 if(!(Find-Control Options)){Press-Control Sidebar}
 Press-Control Options
 $null=Wait-Control SetDark
 foreach($id in 'SetDark','SetLight','SetSystem','SetDark','SetLight','SetDark','SetLight'){
  Press-Control $id
  Start-Sleep -Milliseconds 250
  if($proc.HasExited){throw "Outman crashed while switching theme to $id"}
  $null=Wait-Control $id
  $null=Wait-Control SettingsHeading
 }
 $shot=Join-Path $dir 'theme-light.png'
 Save-LayoutShot theme-light
 Press-Control Done
 if($proc.HasExited){throw 'Outman crashed while leaving theme settings'}
 Write-Output 'Repeated dark, light and system theme changes completed without a hang or crash'
 Close-TestWindow
}
