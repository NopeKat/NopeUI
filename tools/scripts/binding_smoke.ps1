# Runs the C#, Rust and Python samples against the built nopeui.dll.
#
# This is the contact check for the bindings: each language compiles its own
# wrapper and calls the exports the shared library ships. Run it by hand after a
# build; nothing here publishes or packages anything.
[CmdletBinding()]
param(
    [string]$Configuration = 'Release',
    [string]$BuildDirectory = '',
    [switch]$SkipCSharp,
    [switch]$SkipRust,
    [switch]$SkipPython
)

$ErrorActionPreference = 'Stop'

$root = Resolve-Path (Join-Path $PSScriptRoot '../..')
if ($BuildDirectory -eq '') {
    $BuildDirectory = Join-Path $root ".build/x64-$($Configuration.ToLower())/dist/$Configuration"
}
if (-not (Test-Path (Join-Path $BuildDirectory 'nopeui.dll'))) {
    throw "nopeui.dll not found under $BuildDirectory; build first."
}

$env:PATH = "$BuildDirectory;$env:PATH"
$artifacts = Join-Path $root '.build/bindings'
$failed = @()

function Step([string]$label, [scriptblock]$body) {
    Write-Host "== $label" -ForegroundColor Cyan
    & $body
    if ($LASTEXITCODE -ne 0) {
        $script:failed += $label
    }
}

if (-not $SkipCSharp) {
    Step 'csharp' {
        $project = Join-Path $root 'tools/bindings/csharp/smoke'
        & dotnet build $project -c $Configuration --nologo -v q
        if ($LASTEXITCODE -ne 0) { return }
        $exe = Join-Path $artifacts "csharp/bin/Smoke/$($Configuration.ToLower())/NopeUI.Smoke.exe"
        & $exe
    }
}

if (-not $SkipRust) {
    Step 'rust' {
        $crate = Join-Path $root 'tools/bindings/rust'
        $env:NOPEUI_LIB_DIR = $BuildDirectory
        Push-Location $crate
        try {
            & cargo build --release --bin nopeui-smoke
            if ($LASTEXITCODE -ne 0) { return }
            & (Join-Path $artifacts 'rust/release/nopeui-smoke.exe')
        }
        finally {
            Pop-Location
            Remove-Item Env:NOPEUI_LIB_DIR -ErrorAction SilentlyContinue
        }
    }
}

if (-not $SkipPython) {
    Step 'python' {
        & python (Join-Path $root 'tools/bindings/python/nopeui_demo.py') (Join-Path $BuildDirectory 'nopeui.dll')
    }
}

if ($failed.Count -ne 0) {
    Write-Host ("binding smoke failed: " + ($failed -join ', ')) -ForegroundColor Red
    exit 1
}
Write-Host 'binding smoke ok' -ForegroundColor Green
