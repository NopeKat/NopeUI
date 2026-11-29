<#
Verifies that the module dependency guard still rejects a forbidden include
edge. Every case runs against a throwaway tree under the temp folder, so the
repository itself is never touched.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$deps = Join-Path $PSScriptRoot 'deps.ps1'
$failures = 0

function Assert-True([bool]$condition, [string]$message) {
    if ($condition) {
        Write-Output "PASS: $message"
        return
    }
    Write-Output "FAIL: $message"
    $script:failures += 1
}

function New-Fixture([string]$name, [hashtable]$files) {
    $root = Join-Path ([System.IO.Path]::GetTempPath()) "nopeui-deps-$name-$([guid]::NewGuid().ToString('N'))"
    foreach ($folder in @('src', 'include')) {
        New-Item -ItemType Directory -Path (Join-Path $root $folder) -Force | Out-Null
    }
    foreach ($relative in $files.Keys) {
        $path = Join-Path $root $relative
        $directory = Split-Path -Parent $path
        if (-not (Test-Path -LiteralPath $directory)) {
            New-Item -ItemType Directory -Path $directory -Force | Out-Null
        }
        Set-Content -LiteralPath $path -Value $files[$relative] -Encoding utf8
    }
    return $root
}

function Invoke-Guard([string]$root) {
    $output = (& $deps -Root $root *>&1 | Out-String)
    return [pscustomobject]@{ code = $LASTEXITCODE; output = $output }
}

$roots = @()
try {
    # A tree that only uses allowed edges passes and counts them.
    $clean = New-Fixture 'clean' @{
        'src/layout/clean.cpp' = @'
#include <nopeui/base/result.h>
#include <nopeui/theme/theme.h>
#include "nopeui/layout/element.h"
#include "nopeui/unknown_module/thing.h"
'@
        'include/nopeui/base/clean.h' = "#include <nopeui/base/error.h>`n"
    }
    $roots += $clean

    $result = Invoke-Guard $clean
    Assert-True ($result.code -eq 0) 'a clean tree passes'
    Assert-True ($result.output -match 'edges, 0 baseline exemptions') 'the clean tree reports its edge count'
    Assert-True ($result.output -notmatch 'forbidden edge') 'the clean tree reports no violation'

    # A single forbidden edge fails the check and names the edge.
    $broken = New-Fixture 'broken' @{
        'src/base/broken.cpp' = "#include <nopeui/platform/window.h>`n"
    }
    $roots += $broken
    $result = Invoke-Guard $broken
    Assert-True ($result.code -eq 1) 'a forbidden edge fails the check'
    Assert-True ($result.output -match 'forbidden edge: base>platform') 'the violation names both modules'

    # The same edge reached through an internal header is caught as well.
    $nested = New-Fixture 'nested' @{
        'src/base/inner.h' = "#include `"nopeui/controls/button.h`"`n"
        'src/base/outer.cpp' = "#include `"inner.h`"`n"
    }
    $roots += $nested
    $result = Invoke-Guard $nested
    Assert-True ($result.code -eq 1) 'a header edge fails the check'
    Assert-True ($result.output -match 'forbidden edge: base>controls') 'the header edge names both modules'

    # The repository itself must stay inside the layering.
    $result = Invoke-Guard (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
    Assert-True ($result.code -eq 0) 'the repository passes its own guard'
}
finally {
    foreach ($root in $roots) {
        if (Test-Path -LiteralPath $root) {
            Remove-Item -LiteralPath $root -Recurse -Force
        }
    }
}

if ($failures -ne 0) {
    Write-Output "FAILED: $failures dependency guard checks failed"
    exit 1
}
Write-Output 'PASS: the dependency guard rejects forbidden edges'
exit 0
