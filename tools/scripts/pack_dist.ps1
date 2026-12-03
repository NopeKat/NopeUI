# Package the shipped library for both casing conventions.
#
# Usage:
#   pwsh tools/scripts/pack_dist.ps1 [-Configuration Release] [-Version <x.y.z>]
#
# The zip holds one folder per convention so a project can adopt either spelling
# and keep its own naming rules. The version defaults to the one in CMakeLists.

[CmdletBinding()]
param(
    [string]$Configuration = "Release",
    [string]$Version
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not (Test-Path -LiteralPath (Join-Path $root "CMakeLists.txt"))) {
    throw "cannot find CMakeLists.txt above $PSScriptRoot"
}

if (-not $Version) {
    $text = Get-Content -LiteralPath (Join-Path $root "CMakeLists.txt") -Raw
    if ($text -match "project\(NopeUI VERSION ([0-9.]+)") {
        $Version = $Matches[1]
    } else {
        throw "cannot read the project version"
    }
}

$dist = Join-Path $root ".build\x64-release\dist\$Configuration"
$dll = Join-Path $dist "nopeui.dll"
if (-not (Test-Path -LiteralPath $dll)) {
    throw "no build output at $dll; build first"
}

$stage = Join-Path $env:TEMP ("nopeui-pack-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $stage | Out-Null

try {
    $package = Join-Path $stage "NopeUI-$Version"
    # The folder names differ in more than casing: extracted on Windows, two
    # folders called nopeui and NopeUI collapse into one.
    foreach ($variant in @(
            @{ Folder = "lowercase"; Name = "nopeui"; Source = $dist },
            @{ Folder = "pascalcase"; Name = "NopeUI"; Source = Join-Path $dist "NopeUI" })) {
        $target = Join-Path $package $variant.Folder
        $include = Join-Path $target "include\nopeui_c"
        New-Item -ItemType Directory -Path $include -Force | Out-Null

        $sourceDll = Join-Path $variant.Source "$($variant.Name).dll"
        $sourceLib = Join-Path $variant.Source "$($variant.Name).lib"
        if (-not (Test-Path -LiteralPath $sourceDll)) {
            throw "missing $sourceDll"
        }
        Copy-Item -LiteralPath $sourceDll -Destination $target
        if (Test-Path -LiteralPath $sourceLib) {
            Copy-Item -LiteralPath $sourceLib -Destination $target
        }
        Copy-Item -Path (Join-Path $root "include\nopeui_c\*.h") -Destination $include
    }

    $zip = Join-Path $dist "NopeUI-$Version.zip"
    if (Test-Path -LiteralPath $zip) {
        Remove-Item -LiteralPath $zip -Force
    }
    Compress-Archive -Path $package -DestinationPath $zip -CompressionLevel Optimal
    Write-Output $zip
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
}
