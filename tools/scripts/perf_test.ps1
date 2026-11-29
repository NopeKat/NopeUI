<#
Runs the recorded performance baseline as a ctest case.

The gate compares a fresh run against tests/perf/baseline.json, so it needs an
x64-release build and an idle machine. Timing gates flake on a busy desktop,
so the case is opt in: set NOPEUI_PERF_CHECK=1 to make it measure instead of
skipping.
#>
[CmdletBinding()]
param(
    [ValidateSet("x64-debug", "x64-release")]
    [string]$Preset = "x64-release",
    [int]$Runs = 3,
    [int]$Switches = 200,
    [int]$Rows = 100000
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

if ($env:NOPEUI_PERF_CHECK -ne '1') {
    Write-Output 'SKIP: set NOPEUI_PERF_CHECK=1 to run the performance gate'
    exit 0
}

$configuration = if ($Preset -like '*debug') { 'Debug' } else { 'Release' }
$sampleDir = Join-Path $repoRoot ".build\$Preset\samples\$configuration"
$required = @(
    'nopeui_startup_benchmark.exe'
    'nopeui_theme_benchmark.exe'
    'nopeui_text_list_benchmark.exe'
    'nopeui_frame_benchmark.exe'
)
$missing = @($required | Where-Object {
        -not (Test-Path -LiteralPath (Join-Path $sampleDir $_))
    })
if ($missing.Count -gt 0) {
    Write-Output ("SKIP: no {0} benchmark build in {1}; missing {2}. Run build.ps1 -Preset {0} first." -f `
        $Preset, $sampleDir, ($missing -join ', '))
    exit 0
}

& (Join-Path $PSScriptRoot 'perf.ps1') -Preset $Preset -Runs $Runs -Switches $Switches `
    -Rows $Rows -SkipBuild -Compare
exit $LASTEXITCODE
