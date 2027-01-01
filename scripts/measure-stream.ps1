param([Parameter(Mandatory)][string]$Executable)
$ErrorActionPreference='Stop'
$exe=(Resolve-Path -LiteralPath $Executable).Path
& "$PSScriptRoot/test-ui.ps1" -Executable $exe -ParallelOnly
if($LASTEXITCODE){throw 'The isolated ConPTY stream measurement failed'}
