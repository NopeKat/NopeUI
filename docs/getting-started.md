# Getting started

This guide takes a clean machine to a window that uses the NopeUI SDK. It
assumes the preview package `NopeUI-<version>-win-x64.zip` has been unpacked.

## Prerequisites

- Windows 10 version 1809 (build 17763) or later, x64
- Visual Studio 18 2026 with the MSVC 14.50 toolset
- CMake 4.4.4
- C++20, `/MD` (the preview ships Release libraries built against the dynamic CRT)

The full matrix, including what is not supported yet, is in
`compatibility.md`.

## What is in the package

```
NopeUI-<version>-win-x64/
├─ include/nopeui/          public headers
├─ lib/x64/static/md/       static libraries, Release, dynamic CRT
├─ bin/x64/                 NopeUI Gallery
├─ source/                  source archive for the matching commit
├─ package-info.txt         version, build date, variant, and toolchain
├─ LICENSE
└─ README.md
```

There is no installer: unpack the zip anywhere and point the compiler at
`include` and `lib/x64/static/md`.

## A first project

Create a folder with two files. `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.28)
project(hello LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(NOPEUI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NopeUI-0.0.0.0-win-x64")

add_executable(hello WIN32 main.cpp)
target_compile_options(hello PRIVATE /utf-8 /permissive-)
target_include_directories(hello PRIVATE "${NOPEUI_ROOT}/include")
target_link_directories(hello PRIVATE "${NOPEUI_ROOT}/lib/x64/static/md")
target_link_libraries(hello PRIVATE
    nopeui_platform nopeui_controls nopeui_theme nopeui_layout
    nopeui_graphics nopeui_markup nopeui_a11y nopeui_base
    d2d1 d3d11 dxgi dcomp dwrite dwmapi imm32 uiautomationcore
    oleaut32 ole32 windowscodecs user32 advapi32 dbghelp psapi)
```

`main.cpp`:

```cpp
#include <utility>

#include <Windows.h>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/label.h"
#include "nopeui/platform/window.h"

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    auto result = nopeui::Window::Create(900, 600, u"Hello NopeUI");
    if (!result.ok()) {
        return 1;
    }
    auto window = std::move(result).value();

    // Border owns the theme background and hides the placeholder scene.
    auto page = nopeui::Border::Create();
    page->SetPadding(nopeui::Thickness{24.0f, 24.0f, 24.0f, 24.0f});
    page->SetChild(nopeui::Label::Create(L"Hello from the NopeUI SDK"));
    window->SetContent(page);
    window->Show();

    auto loop = nopeui::RunMessageLoop();
    return loop.ok() ? loop.value() : 1;
}
```

Build and run:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
.\build\Release\hello.exe
```

The window opens with the system light or dark palette, scales with the monitor
DPI, and resizes without extra code. To force a palette, call
`window->SetTheme(nopeui::DarkTheme())` before `Show()`.

## Next steps

- `compatibility.md` for what the preview does and does not support
- `bin/x64/nopeui_gallery.exe` for the controls in use
- The headers under `include/nopeui/` are the API reference until the generated
  one exists; every public type is commented at its declaration
