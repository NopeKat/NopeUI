// Covers the watchdog thread directly: a window that stops answering makes it
// log the hang and write one dump, a responsive window clears the guard again,
// and the resource sampler keeps reporting.

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include "nopeui/base/diagnostic.h"

#include "../test_check.h"

#include "base/diagnostic_internal.h"

namespace {

namespace fs = std::filesystem;

std::wstring TempDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    ::GetTempPathW(MAX_PATH, buffer);
    const std::wstring path = std::wstring(buffer) + L"NopeUI-watchdog-test-" +
                              std::to_wstring(::GetCurrentProcessId());
    ::CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

std::string Utf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int length = static_cast<int>(text.size());
    const int bytes = ::WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), length, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(bytes), '\0');
    ::WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), length, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::string ReadLogs(const fs::path& directory) {
    std::string text;
    for (int index = 0; index <= 2; ++index) {
        const fs::path candidate = index == 0
            ? directory / "diagnostics.log"
            : directory / ("diagnostics." + std::to_string(index) + ".log");
        std::ifstream in(candidate, std::ios::binary);
        if (!in) {
            continue;
        }
        text.append(std::istreambuf_iterator<char>(in),
            std::istreambuf_iterator<char>());
    }
    return text;
}

// A plain window with no message loop behind it: while the main thread sleeps
// the watchdog's probe of this window runs out of time.
bool CreateProbeWindow(HWND* window) {
    WNDCLASSW description{};
    description.lpfnWndProc = ::DefWindowProcW;
    description.hInstance = ::GetModuleHandleW(nullptr);
    description.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    description.lpszClassName = L"NopeUIWatchdogProbe";
    if (::RegisterClassW(&description) == 0 &&
        ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    *window = ::CreateWindowExW(0, L"NopeUIWatchdogProbe", L"watchdog probe",
        WS_OVERLAPPEDWINDOW, 40, 40, 160, 100, nullptr, nullptr,
        description.hInstance, nullptr);
    if (*window == nullptr) {
        return false;
    }
    ::ShowWindow(*window, SW_SHOWNOACTIVATE);
    ::UpdateWindow(*window);
    return true;
}

void PumpFor(int milliseconds) {
    const ULONGLONG end = ::GetTickCount64() + static_cast<ULONGLONG>(milliseconds);
    while (::GetTickCount64() < end) {
        MSG message{};
        while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&message);
            ::DispatchMessageW(&message);
        }
        ::Sleep(20);
    }
}

}  // namespace

int main() {
    const std::wstring temp = TempDirectory();
    const std::string directory = Utf8(temp);

    nopeui::DiagnosticOptions options;
    options.directory = directory;
    options.max_file_bytes = 8u * 1024u;
    options.max_files = 2;
    // The watchdog is driven by this test, not by the diagnostics thread.
    options.detect_hangs = false;
    options.resource_interval_seconds = 0;
    NOPEUI_CHECK(nopeui::StartDiagnostics(options).ok());

    HWND window = nullptr;
    NOPEUI_CHECK(CreateProbeWindow(&window));

    nopeui::diagnostic_detail::PrepareWatchdog();
    std::atomic<bool> joined{false};
    std::thread watchdog([&joined] {
        nopeui::diagnostic_detail::RunWatchdog(40, 1);
        joined.store(true);
    });

    // No message pumping for longer than the probe timeout: the watchdog must
    // report the hang and write its single dump while the guard is up.
    ::Sleep(1500);
    PumpFor(800);

    nopeui::diagnostic_detail::RequestWatchdogStop();
    watchdog.join();
    NOPEUI_CHECK(joined.load());

    nopeui::StopDiagnostics();

    const std::string log = ReadLogs(temp);
    NOPEUI_CHECK(log.find("ui thread unresponsive for 40 ms") != std::string::npos);
    NOPEUI_CHECK(log.find("ui thread responsive again") != std::string::npos);
    NOPEUI_CHECK(log.find("resources: ") != std::string::npos);
    NOPEUI_CHECK(log.find("hang minidump") != std::string::npos);

    bool hang_dump = false;
    for (const auto& entry : fs::directory_iterator(fs::path(temp))) {
        if (entry.is_regular_file() && entry.path().extension() == ".dmp" &&
            entry.path().filename().string().rfind("hang-", 0) == 0) {
            hang_dump = entry.file_size() > 1024;
        }
    }
    NOPEUI_CHECK(hang_dump);

    // A second pass that stops before any probe runs must return at once.
    nopeui::diagnostic_detail::PrepareWatchdog();
    std::thread fast([] {
        nopeui::diagnostic_detail::RunWatchdog(0, 0);
    });
    nopeui::diagnostic_detail::RequestWatchdogStop();
    fast.join();

    ::DestroyWindow(window);
    ::UnregisterClassW(L"NopeUIWatchdogProbe", ::GetModuleHandleW(nullptr));

    std::error_code ignored;
    fs::remove_all(fs::path(temp), ignored);
    return 0;
}
