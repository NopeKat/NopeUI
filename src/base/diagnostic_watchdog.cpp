#include "nopeui/base/diagnostic.h"

#include <Windows.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

#include "diagnostic_internal.h"

using namespace nopeui::diagnostic_detail;

namespace {

// Only one hang dump per hang: the probe keeps the guard up until the window
// answers again, so a long hang does not flood the directory.
LONG g_hang_guard = 0;
std::atomic<bool> g_watchdog_stop{false};
std::mutex g_watchdog_mutex;
std::condition_variable g_watchdog_wakeup;
struct ProbeContext {
    DWORD process_id = 0;
    unsigned timeout_ms = 0;
    HWND hung = nullptr;
};

BOOL CALLBACK ProbeWindow(HWND hwnd, LPARAM parameter) {
    auto* context = reinterpret_cast<ProbeContext*>(parameter);
    DWORD process_id = 0;
    ::GetWindowThreadProcessId(hwnd, &process_id);
    if (process_id != context->process_id || ::IsWindowVisible(hwnd) == FALSE) {
        return TRUE;
    }

    DWORD_PTR result = 0;
    const LRESULT answered = ::SendMessageTimeoutW(
        hwnd,
        WM_NULL,
        0,
        0,
        SMTO_ABORTIFHUNG | SMTO_BLOCK,
        context->timeout_ms,
        &result);
    if (answered == 0 && ::GetLastError() == ERROR_TIMEOUT) {
        context->hung = hwnd;
        return FALSE;
    }
    return TRUE;
}

void WriteHangDump() noexcept {
    if (::InterlockedCompareExchange(&g_hang_guard, 1, 0) != 0) {
        return;
    }
    wchar_t path[512]{};
    const bool built = BuildDumpPath(L"hang", path, ARRAYSIZE(path));
    const bool dumped = built && WriteMinidump(path, nullptr);
    nopeui::LogMessage(
        nopeui::LogLevel::Warning,
        dumped ? "hang minidump written" : "hang minidump failed");
    if (!dumped) {
        ::InterlockedExchange(&g_hang_guard, 0);
    }
}

}  // namespace

namespace nopeui::diagnostic_detail {

void PrepareWatchdog() noexcept {
    g_watchdog_stop.store(false, std::memory_order_relaxed);
}

void RunWatchdog(unsigned hang_timeout_ms, unsigned resource_seconds) {
    bool hung = false;
    auto next_resources = std::chrono::steady_clock::now() +
                          std::chrono::seconds(resource_seconds > 0 ? resource_seconds : 1);

    while (!g_watchdog_stop.load(std::memory_order_relaxed)) {
        {
            std::unique_lock<std::mutex> lock(g_watchdog_mutex);
            g_watchdog_wakeup.wait_for(
                lock,
                std::chrono::milliseconds(250),
                [] { return g_watchdog_stop.load(std::memory_order_relaxed); });
        }
        if (g_watchdog_stop.load(std::memory_order_relaxed)) {
            break;
        }

        if (hang_timeout_ms > 0) {
            ProbeContext context{};
            context.process_id = ::GetCurrentProcessId();
            context.timeout_ms = hang_timeout_ms;
            ::EnumWindows(&ProbeWindow, reinterpret_cast<LPARAM>(&context));

            if (context.hung != nullptr) {
                if (!hung) {
                    hung = true;
                    nopeui::LogMessage(
                        nopeui::LogLevel::Warning,
                        "ui thread unresponsive for " + std::to_string(hang_timeout_ms) + " ms");
                    WriteHangDump();
                }
            } else if (hung) {
                hung = false;
                ::InterlockedExchange(&g_hang_guard, 0);
                nopeui::LogMessage(nopeui::LogLevel::Info, "ui thread responsive again");
            }
        }

        if (resource_seconds > 0 && std::chrono::steady_clock::now() >= next_resources) {
            nopeui::LogMessage(nopeui::LogLevel::Info, "resources: " + ResourceSummary());
            next_resources += std::chrono::seconds(resource_seconds);
        }
    }
}

void RequestWatchdogStop() noexcept {
    g_watchdog_stop.store(true, std::memory_order_relaxed);
    g_watchdog_wakeup.notify_all();
}

}  // namespace nopeui::diagnostic_detail
