#ifndef NOPEUI_PLATFORM_WINDOW_INTERNAL_H_
#define NOPEUI_PLATFORM_WINDOW_INTERNAL_H_

#include <Windows.h>

#include <imm.h>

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
constexpr UINT kToolTipDelayMs = 600;
constexpr UINT kFrameRetryIntervalMs = 4;
// How many recreate attempts a lost device gets before the window stops asking.
constexpr unsigned kMaxRecreateFailures = 5;
constexpr UINT kClosePopupMessage = WM_APP + 7;
constexpr UINT kRecreateGraphicsMessage = WM_APP + 8;
constexpr UINT kLiveResizeIntervalMs = 8;
constexpr UINT kResizeSettleIntervalMs = 300;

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

inline std::wstring ReadImeString(HWND hwnd, DWORD type) {
    HIMC context = ImmGetContext(hwnd);
    if (context == nullptr) {
        return {};
    }
    const LONG bytes = ImmGetCompositionStringW(context, type, nullptr, 0);
    std::wstring text;
    if (bytes > 0) {
        text.resize(static_cast<std::size_t>(bytes) / sizeof(wchar_t));
        ImmGetCompositionStringW(
            context,
            type,
            text.data(),
            static_cast<DWORD>(bytes));
    }
    ImmReleaseContext(hwnd, context);
    return text;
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
