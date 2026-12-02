# Compatibility

What the preview SDK supports, and the reason behind each limit. Anything not
listed here is unsupported even if it happens to compile.

## Matrix

| Dimension | Preview status | Notes |
| --- | --- | --- |
| OS | Windows 10 1809 (17763) and later | Validated on the current machine only; a clean Win10 run is still pending |
| Architecture | x64 | ARM64 is part of the quarterly all-variant SDK, not built yet |
| Compiler | MSVC 14.50 (`_MSC_VER` 1950, v145) | Other toolset versions are not tested |
| Language | C++20 | `/permissive-` and `/utf-8` are expected |
| CRT | `/MD`, dynamic | Static CRT (`/MT`) is decided but not landed; the Debug `/MDd` configuration has no matching libraries |
| Library form | Static `.lib`, Release only | Debug libraries are not shipped; link Release from both Debug and Release app configurations |
| IDE generator | `Visual Studio 18 2026` | Ninja is not used |
| Windows SDK | 10.0.26100.0 | Compile-time declarations only; the runtime uses the system DLLs |
| Package format | Zip, portable | No MSIX, no installer, no NuGet package yet |

## Graphics

- Direct3D 11.1 core interfaces for the composition swap chain; no D3D12 and no
  compiled shaders
- DXGI 1.2 (`IDXGIFactory2`, `IDXGISwapChain1`, `IDXGISwapChain2`)
- Direct2D 1.0 and 1.1; DirectComposition 1.0
- DirectWrite: the 1.0 layout path ships today; the DWrite 3 font-axis path
  (`IDWriteFactory5`, `IDWriteFontFace5`) is the planned baseline for Segoe UI
  Variable
- WIC for PNG encode and decode, bitmap cache, and the software fallback
- Remote sessions and `SetSoftwareRender(true)` use WIC software rasterization;
  software and hardware output match pixel for pixel in the golden images

## Behavior the preview covers

- Window creation, the message loop, async commit, DPI changes, and live resize
- Element tree with Measure/Arrange/HitTest/Paint; layout panels, scroll viewer,
  virtualizing list, and the controls listed in the README
- Light, dark, and high contrast palettes; system app theme following
- UI Automation providers for the controls that ship
- XAML: the supported subset only, with `tools/xaml_fuzz` as the regression gate

## Known gaps

- IME: IMM32 backs the text input interface for now; the TSF backend lands in P3
- XAML: no `x:Bind`, no full template or state model, no designer round trip
- DPI: `WM_DPICHANGED` is covered by a unit test, but dragging between monitors
  with different scales still needs a manual pass on real hardware
- Accessibility: UIA providers exist, but the full pattern set and high contrast
  audit are P4 work
- No symbol package: Release binaries ship without PDB files

## Visual baseline

Pixel comparisons target Windows 11 26H2 at nine scale steps from 100% through
400% (100, 125, 150, 175, 200, 225, 250, 300, 400), in Light and Dark. Mica and
Acrylic are disabled on both sides, icons follow the project's own spec and are
excluded from the diff, and text uses Segoe UI Variable through the DWrite 3
axes.

## Versioning

The preview version is `0.0.0.0`: the fourth field is the channel code. Release
titles use three fields, for example `NopeUI 0.0.0 (nightly)`. Breaking changes
are allowed between previews; the changelog records each one.
