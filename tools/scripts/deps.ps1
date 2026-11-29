<#
Checks the module include graph against the layering this project intends.
Every module may only include the modules listed in $allowed; anything else
is a violation unless it is listed in $baseline with a reason.

The check reads #include lines only, so it runs in a second and needs no build.
#>
[CmdletBinding()]
param(
    # Tree to check. The default is this repository; tests point it at a
    # throwaway fixture so the check itself can be verified.
    [string]$Root = ""
)

$ErrorActionPreference = 'Stop'
$repoRoot = if ([string]::IsNullOrWhiteSpace($Root)) {
    Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
}
else {
    (Resolve-Path -LiteralPath $Root).Path
}

# Allowed edges, bottom-up. A module may include what it lists here.
$allowed = @{
    base       = @()
    properties = @('base')
    theme      = @('base', 'properties')
    graphics   = @('base')
    layout     = @('base', 'properties', 'theme')
    controls   = @('base', 'layout', 'graphics', 'theme', 'properties')
    markup     = @('base', 'layout', 'controls', 'theme', 'properties')
    a11y       = @('base', 'layout')
    platform   = @('base', 'theme', 'graphics', 'layout', 'controls', 'a11y', 'properties')
}

# Edges that predate this check. Each one needs a reason, and the line has to
# go once the edge is gone so it cannot come back unnoticed.
$baseline = @()

$edges = @{}
foreach ($root in @('src', 'include')) {
    $base = Join-Path $repoRoot $root
    Get-ChildItem $base -Recurse -File -Include *.h,*.cpp | ForEach-Object {
        $relative = $_.FullName.Substring($repoRoot.Length + 1)
        $parts = $relative.Split('\')
        $owner = $null
        if ($parts[0] -eq 'src') { $owner = $parts[1] }
        elseif ($parts.Count -gt 2 -and $parts[1] -eq 'nopeui') { $owner = $parts[2] }
        if (-not $owner -or -not $allowed.ContainsKey($owner)) { return }

        $text = [IO.File]::ReadAllText($_.FullName)
        foreach ($match in [regex]::Matches($text, '#include\s+["<]nopeui/([a-z0-9_]+)/')) {
            $target = $match.Groups[1].Value
            if ($target -ne $owner -and $allowed.ContainsKey($target)) {
                $edges["$owner>$target"] = $true
            }
        }
    }
}

$violations = @()
foreach ($edge in ($edges.Keys | Sort-Object)) {
    $owner, $target = $edge.Split('>')
    if ($allowed[$owner] -contains $target) { continue }
    if ($baseline -contains $edge) { continue }
    $violations += $edge
}

$exempt = @($edges.Keys | Where-Object { $baseline -contains $_ }).Count
if ($violations.Count -gt 0) {
    Write-Host 'module dependency check failed:'
    foreach ($violation in $violations) {
        Write-Host "  forbidden edge: $violation"
    }
    exit 1
}

Write-Host "module dependency check passed: $($edges.Count) edges, $exempt baseline exemptions."
exit 0