# Checks that the shared UI files are identical in Stolon and Spora.
# Line endings are ignored in source files, because Git may check them out as CRLF.
# Usage: powershell -ExecutionPolicy Bypass -File scripts/check-shared-ui.ps1 -Other ..\Spora
param([Parameter(Mandatory = $true)][string]$Other)

$ErrorActionPreference = 'Stop'
$here = Split-Path $PSScriptRoot -Parent
$there = (Resolve-Path $Other).Path

# Relative path -> contents of every shared file in one repository. Latin-1 keeps every byte.
function Get-SharedFiles([string]$Root) {
    $files = @{}
    foreach ($folder in 'Assets', 'Components', 'LookAndFeel', 'Theme') {
        foreach ($file in Get-ChildItem (Join-Path $Root "Source\UI\$folder") -File -Recurse) {
            $content = [IO.File]::ReadAllText($file.FullName, [Text.Encoding]::GetEncoding(28591))
            if ($file.Extension -in '.h', '.cpp', '.txt') { $content = $content.Replace("`r`n", "`n") }
            $files[$file.FullName.Substring($Root.Length + 1)] = $content
        }
    }
    return $files
}

$a = Get-SharedFiles $here
$b = Get-SharedFiles $there
$different = @(@($a.Keys) + @($b.Keys) | Sort-Object -Unique | Where-Object { $a[$_] -cne $b[$_] })

if ($different.Count -gt 0) {
    Write-Output 'Different or missing on one side:'
    $different | ForEach-Object { Write-Output "  $_" }
    exit 1
}

Write-Output "OK: $($a.Count) shared UI files are identical."
