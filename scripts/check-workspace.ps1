param([string]$Client = "$PSScriptRoot/../apps/windows/AgentWorkspace")
$ErrorActionPreference = 'Stop'

# The client loads loose XAML. A stale entry point can compile even if its controls are gone.
$views = Join-Path $Client 'Views'
$markup = [xml](Get-Content -LiteralPath "$views/Workspace.xaml" -Raw -Encoding utf8)
$ns = [Xml.XmlNamespaceManager]::new($markup.NameTable)
$ns.AddNamespace('x', 'http://schemas.microsoft.com/winfx/2006/xaml')
$names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($attr in $markup.SelectNodes('//@x:Name', $ns)) {
    $null = $names.Add($attr.Value)
}

$pending = [Collections.Generic.Queue[string]]::new()
$pending.Enqueue((Resolve-Path -LiteralPath "$Client/main.cpp").Path)
$checked = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$issues = [Collections.Generic.List[string]]::new()
while ($pending.Count) {
    $path = $pending.Dequeue()
    if (!$checked.Add($path)) { continue }
    $source = Get-Content -LiteralPath $path -Raw -Encoding utf8
    foreach ($match in [regex]::Matches($source, '(?m)^\s*#include\s+"([^"]+\.inl)"')) {
        $pending.Enqueue((Resolve-Path -LiteralPath (Join-Path (Split-Path $path) $match.Groups[1].Value)).Path)
    }
    foreach ($match in [regex]::Matches($source, '\b(?:control<[^>\r\n]+>|button|text|show|stack)\(L"(\w+)"\s*[,)]')) {
        $id = $match.Groups[1].Value
        if (!$names.Contains($id)) { $issues.Add("$(Split-Path -Leaf $path) references missing x:Name '$id'") }
    }
}
foreach ($file in Get-ChildItem -LiteralPath $views -Filter '*.inl' -File) {
    if (!$checked.Contains($file.FullName)) { $issues.Add("main.cpp does not include $($file.Name)") }
}
if ($issues.Count) { throw ($issues -join [Environment]::NewLine) }
Write-Output "Workspace.xaml has $($names.Count) names. Checked literal references in $($checked.Count) source files."
