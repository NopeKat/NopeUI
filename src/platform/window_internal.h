#ifndef NOPEUI_PLATFORM_WINDOW_INTERNAL_H_
#define NOPEUI_PLATFORM_WINDOW_INTERNAL_H_

#include <Windows.h>

#include <mutex>
#include <string>
#include <string_view>

#include "nopeui/graphics/scene.h"
#include "nopeui/theme/theme.h"

// Win32 helpers and timer ids shared by the window translation units.
// They moved out of window.cpp so that input, resize, and render can live
// in their own files without duplicating them.

constexpr const wchar_t* kWindowClassName = L"NopeUI.Window";
constexpr UINT_PTR kLiveResizeTimerId = 2;
constexpr UINT_PTR kResizeSettleTimerId = 3;
constexpr UINT_PTR kToolTipTimerId = 4;
constexpr UINT_PTR kFrameRetryTimerId = 5;
constexpr UINT_PTR kCaretBlinkTimerId = 6;
constexpr UINT kToolTipDelayMs = 600;
constexpr UINT kFrameRetryIntervalMs = 4;
// How many recreate attempts a lost device gets before the window stops asking.
constexpr unsigned kMaxRecreateFailures = 5;
constexpr UINT kClosePopupMessage = WM_APP + 7;
constexpr UINT kRecreateGraphicsMessage = WM_APP + 8;
constexpr UINT kLiveResizeIntervalMs = 8;
constexpr UINT kResizeSettleIntervalMs = 300;
// Custom title bar geometry, in DIPs. The strip sits above the content and the
// caption buttons are system-hit-tested so Snap Layouts keeps working.
constexpr float kTitleBarHeightDip = 32.0f;
constexpr float kCaptionButtonWidthDip = 46.0f;
constexpr int kCaptionButtonCount = 3;
// The window keeps the whole client area, so the resize band is carved out of
// the content edge. Two DIP keeps the caption cells almost whole while still
// leaving the pointer a band to grab.
constexpr float kResizeBorderDip = 1.0f;

inline void EnableDpiAwareness() noexcept {
    static std::once_flag once;
    std::call_once(once, [] {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    });
}

inline float DpiScaleFrom(UINT dpi) noexcept {
    return dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
}

inline UINT QueryWindowDpi(HWND hwnd) noexcept {
    if (hwnd != nullptr) {
        const UINT dpi = GetDpiForWindow(hwnd);
        if (dpi > 0) {
            return dpi;
        }
    }
    const UINT dpi = GetDpiForSystem();
    return dpi > 0 ? dpi : 96;
}

inline std::wstring ToWideString(std::u16string_view text) {
    std::wstring result;
    result.reserve(text.size());
    for (const char16_t character : text) {
        result.push_back(static_cast<wchar_t>(character));
    }
    return result;
}

namespace nopeui {
inline graphics::ScenePalette PaletteFromTheme(const Theme& theme) noexcept {
    graphics::ScenePalette palette;
    palette.background = theme.background;
    palette.accent = theme.accent;
    palette.text = theme.text;
    return palette;
}
}  // namespace nopeui

#endif
