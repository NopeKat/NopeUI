#ifndef NOPEUI_PLATFORM_PRESENT_DETAIL_H_
#define NOPEUI_PLATFORM_PRESENT_DETAIL_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <dwmapi.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <string>

#include "nopeui/base/diagnostic_log.h"
#include "nopeui/base/strings.h"

// Presentation constants and Win32 helpers shared by the DirectComposition
// path. They used to sit in window.cpp; they belong to the presentation layer
// and are kept here so that layer can be read on its own.

// The window installs this timer; the presentation layer only reads it.
constexpr UINT_PTR kCommitTimerId = 1;
constexpr std::size_t kMaxQueuedCommits = 1;
constexpr int kMaxAsyncSurfaces = 3;
constexpr int kMinAsyncSurfaces = 2;
constexpr int kFlipBufferCount = 2;
// Two queued frames keep the pipeline fed; the waitable object is what stops
// Present from blocking when the compositor is behind.
constexpr UINT kFlipMaxFrameLatency = 2;
// D3D11 flip-model presentation keeps buffer 0 as the back buffer. D2D can
// create a target bitmap for that buffer, but not for buffer 1; rotating the
// target index makes every frame after the first fail before Present.
constexpr int kFlipTargetCount = 1;

// The wait from a submit to the next vblank, in milliseconds, from numbers
// alone. Keeping the arithmetic separate lets a test pin the loop without a
// compositor that happens to be between vblanks.
inline double VblankWaitMilliseconds(
    LONGLONG submit_qpc,
    LONGLONG vblank_qpc,
    LONGLONG refresh_period_qpc,
    LONGLONG now_qpc,
    LONGLONG frequency) noexcept {
    if (vblank_qpc <= 0 || refresh_period_qpc <= 0 || frequency <= 0) {
        return 0.0;
    }
    LONGLONG next_vblank = vblank_qpc;
    while (next_vblank <= now_qpc) {
        next_vblank += refresh_period_qpc;
    }
    const double milliseconds =
        static_cast<double>(next_vblank - submit_qpc) * 1000.0 /
        static_cast<double>(frequency);
    return std::max(0.0, milliseconds);
}

inline double MillisecondsToNextVblank(LONGLONG submit_qpc) noexcept {
    DWM_TIMING_INFO timing{};
    timing.cbSize = sizeof(timing);
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &timing)) ||
        timing.qpcRefreshPeriod <= 0 ||
        timing.qpcVBlank <= 0) {
        return 0.0;
    }

    LARGE_INTEGER frequency{};
    LARGE_INTEGER now{};
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&now)) {
        return 0.0;
    }

    return VblankWaitMilliseconds(
        submit_qpc,
        timing.qpcVBlank,
        timing.qpcRefreshPeriod,
        now.QuadPart,
        frequency.QuadPart);
}


inline double QueryRefreshIntervalMilliseconds(HWND hwnd) noexcept {
    DWM_TIMING_INFO timing{};
    timing.cbSize = sizeof(timing);
    if (SUCCEEDED(DwmGetCompositionTimingInfo(hwnd, &timing)) && timing.qpcRefreshPeriod > 0) {
        LARGE_INTEGER frequency{};
        if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0) {
            const double milliseconds =
                static_cast<double>(timing.qpcRefreshPeriod) * 1000.0 /
                static_cast<double>(frequency.QuadPart);
            return std::clamp(milliseconds, 1.0, 1000.0);
        }
    }
    return 1000.0 / 120.0;
}

inline std::string ToUtf8String(const std::wstring& text) {
    std::u16string utf16;
    utf16.reserve(text.size());
    for (const wchar_t character : text) {
        utf16.push_back(static_cast<char16_t>(character));
    }
    auto converted = nopeui::Utf16ToUtf8(utf16);
    return converted.ok() ? converted.value() : std::string();
}

// One line at the first window: which GPU backs the Direct2D device, or WARP
// when the hardware device was unavailable right after WARP fallback.
inline void LogAdapterOnce(IDXGIDevice* device) {
    static std::once_flag once;
    std::call_once(once, [device] {
        if (device == nullptr) {
            return;
        }
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (FAILED(device->GetAdapter(adapter.GetAddressOf()))) {
            return;
        }
        DXGI_ADAPTER_DESC description{};
        if (FAILED(adapter->GetDesc(&description))) {
            return;
        }

        std::string text = "gpu: ";
        text += ToUtf8String(description.Description);
        char numbers[128]{};
        std::snprintf(
            numbers,
            sizeof(numbers),
            ", vendor 0x%04X, device 0x%04X, video %llu MB",
            static_cast<unsigned>(description.VendorId),
            static_cast<unsigned>(description.DeviceId),
            static_cast<unsigned long long>(
                description.DedicatedVideoMemory / (1024ull * 1024ull)));
        nopeui::LogMessage(nopeui::LogLevel::Info, text + numbers);
    });
}

inline std::string PlatformError(const char* operation, HRESULT result) {
    char message[160];
    std::snprintf(
        message,
        sizeof(message),
        "%s failed with HRESULT 0x%08X",
        operation,
        static_cast<unsigned int>(result));
    return message;
}

#endif
