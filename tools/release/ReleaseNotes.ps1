# Prints the CHANGELOG.md section for a stable or dev version.
param(
    [Parameter(Mandatory)][string]$Version
)

$changelog = Get-Content (Join-Path $PSScriptRoot '../../CHANGELOG.md') -Raw

function Get-Section([string]$Name) {
    # The link definitions that close the file end the oldest section.
    $pattern = '(?ms)^## \[' + [regex]::Escape($Name) + '\][^\n]*\n(.*?)(?=^## |^\[[^\]]+\]: |\z)'
    if ($changelog -match $pattern) { $Matches[1].Trim() }
}

$base, $dev = $Version -split '-dev\.'
$notes = Get-Section $base
# A dev build of a version that is not prepared yet is the unreleased work.
if ($null -eq $notes -and $dev) { $notes = Get-Section 'Unreleased' }
if ($null -eq $notes) { throw "CHANGELOG.md has no section for $Version." }
$notes
