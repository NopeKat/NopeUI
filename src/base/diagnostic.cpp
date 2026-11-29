#include "nopeui/base/diagnostic.h"

#include <Windows.h>
#include <dbghelp.h>
#include <psapi.h>
#include <strsafe.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "nopeui/base/strings.h"
#include "nopeui/base/version.h"

#include "diagnostic_internal.h"

using namespace nopeui::diagnostic_detail;

namespace {

constexpr std::size_t kMinimumFileBytes = 256;
constexpr std::size_t kMaximumFileBytes = 256u * 1024u * 1024u;
constexpr unsigned kMaximumFiles = 16;
constexpr std::size_t kMaximumPathLength = 32768;

struct State {
    std::mutex mutex;
    std::FILE* file = nullptr;
    std::string directory_utf8;
    std::wstring directory_wide;
    std::size_t max_file_bytes = 2u * 1024u * 1024u;
    unsigned max_files = 3;
    bool capture_crashes = false;
    PVOID veh_handle = nullptr;
    std::thread watchdog;
};

State g_state;

std::string_view LevelName(nopeui::LogLevel level) noexcept {
    switch (level) {
        case nopeui::LogLevel::Trace:
            return "trace";
        case nopeui::LogLevel::Info:
            return "info";
        case nopeui::LogLevel::Warning:
            return "warning";
        case nopeui::LogLevel::Error:
            return "error";
        case nopeui::LogLevel::Fatal:
            return "fatal";
    }
    return "info";
}

std::string Timestamp() {
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    char text[32]{};
    std::snprintf(
        text,
        std::size(text),
        "%04u-%02u-%02u %02u:%02u:%02u.%03u",
        static_cast<unsigned>(now.wYear),
        static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute),
        static_cast<unsigned>(now.wSecond),
        static_cast<unsigned>(now.wMilliseconds));
    return text;
}


std::wstring LogPath(unsigned index) {
    std::wstring path = g_state.directory_wide;
    path += L"\\diagnostics";
    if (index != 0) {
        path += L".";
        path += std::to_wstring(index);
    }
    path += L".log";
    return path;
}

std::FILE* OpenLogFile(const std::wstring& path) noexcept {
    // Sharing stays open so a report tool can copy the log while the app runs,
    // and the crash filter can append its last line through Win32.
    return _wfsopen(path.c_str(), L"ab", _SH_DENYNO);
}

void CloseLogFile() noexcept {
    if (g_state.file != nullptr) {
        std::fclose(g_state.file);
        g_state.file = nullptr;
    }
}

void RotateLogLocked();

void WriteLineLocked(nopeui::LogLevel level, std::string_view message) {
    if (g_state.file == nullptr) {
        return;
    }

    std::string line;
    line.reserve(message.size() + 48);
    line += Timestamp();
    line += " [";
    line += LevelName(level);
    line += "] ";
    line += message;
    line += "\n";

    std::fwrite(line.data(), 1, line.size(), g_state.file);
    std::fflush(g_state.file);
    const long size = std::ftell(g_state.file);
    if (size >= 0 && static_cast<std::size_t>(size) >= g_state.max_file_bytes) {
        RotateLogLocked();
    }
}

void RotateLogLocked() {
    CloseLogFile();
    for (unsigned index = g_state.max_files; index > 1; --index) {
        ::MoveFileExW(
            LogPath(index - 1).c_str(),
            LogPath(index).c_str(),
            MOVEFILE_REPLACE_EXISTING);
    }
    const std::wstring current = LogPath(0);
    ::MoveFileExW(current.c_str(), LogPath(1).c_str(), MOVEFILE_REPLACE_EXISTING);
    g_state.file = OpenLogFile(current);
}

bool CreateDirectoryTree(const std::wstring& path) noexcept {
    if (path.empty()) {
        return false;
    }
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos && slash > 0) {
        if (!CreateDirectoryTree(path.substr(0, slash))) {
            return false;
        }
    }
    if (::CreateDirectoryW(path.c_str(), nullptr) != 0) {
        return true;
    }
    return ::GetLastError() == ERROR_ALREADY_EXISTS;
}

nopeui::Result<std::wstring> ResolveDirectory(std::string_view directory) {
    if (!directory.empty()) {
        auto converted = nopeui::Utf8ToUtf16(directory);
        if (!converted.ok()) {
            return nopeui::Result<std::wstring>::Fail(converted.error());
        }
        return nopeui::Result<std::wstring>::Ok(
            std::wstring(converted.value().begin(), converted.value().end()));
    }

    wchar_t local_app_data[kMaximumPathLength]{};
    const DWORD length = ::GetEnvironmentVariableW(
        L"LOCALAPPDATA",
        local_app_data,
        static_cast<DWORD>(kMaximumPathLength));
    if (length == 0 || static_cast<std::size_t>(length) >= kMaximumPathLength) {
        return nopeui::Result<std::wstring>::Fail(
            nopeui::Error{nopeui::ErrorCode::PlatformFailure, "LOCALAPPDATA is not available"});
    }
    return nopeui::Result<std::wstring>::Ok(
        std::wstring(local_app_data) + L"\\NopeUI\\diagnostics");
}



}  // namespace

namespace nopeui::diagnostic_detail {

// The crash unit runs these on the faulting thread, so they read the start up
// state without taking the lock that the logging path holds.
bool CrashCaptureActive() noexcept {
    return g_state.capture_crashes && !g_state.directory_wide.empty();
}

const std::wstring& CrashDirectory() noexcept {
    return g_state.directory_wide;
}

}  // namespace nopeui::diagnostic_detail

namespace nopeui {

Result<void> StartDiagnostics(DiagnosticOptions options) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        if (g_state.file != nullptr) {
            return Result<void>::Ok();
        }

        auto directory = ResolveDirectory(options.directory);
        if (!directory.ok()) {
            return Result<void>::Fail(directory.error());
        }
        if (!CreateDirectoryTree(directory.value())) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, "diagnostic directory cannot be created"});
        }

        g_state.directory_wide = std::move(directory).value();
        std::u16string utf16;
        utf16.reserve(g_state.directory_wide.size());
        for (const wchar_t character : g_state.directory_wide) {
            utf16.push_back(static_cast<char16_t>(character));
        }
        auto utf8 = Utf16ToUtf8(utf16);
        if (!utf8.ok()) {
            return Result<void>::Fail(utf8.error());
        }
        g_state.directory_utf8 = std::move(utf8).value();

        g_state.max_file_bytes = std::clamp(
            options.max_file_bytes, kMinimumFileBytes, kMaximumFileBytes);
        g_state.max_files = std::clamp(options.max_files, 1u, kMaximumFiles);

        const std::wstring log_path = LogPath(0);
        SetCrashLogPath(log_path);
        g_state.file = OpenLogFile(log_path);
        if (g_state.file == nullptr) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, "diagnostics.log cannot be opened"});
        }

        g_state.capture_crashes = options.capture_crashes;
        if (g_state.capture_crashes) {
            g_state.veh_handle = ::AddVectoredExceptionHandler(1, &OnFirstChanceException);
            ::SetUnhandledExceptionFilter(&OnUnhandledException);
        }

        WriteLineLocked(
            LogLevel::Info,
            std::string("NopeUI ") + VersionString() + " diagnostics started");
        WriteLineLocked(LogLevel::Info, g_state.directory_utf8);

        // Before the first window the process may not have declared DPI
        // awareness, and a DPI query would then answer 96. Declare the
        // framework's per-monitor mode so the snapshot reports the real DPI.
        ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        std::string environment = EnvironmentSummaryInternal();
        std::string compact;
        compact.reserve(environment.size());
        for (const char character : environment) {
            if (character == '\n') {
                compact += " | ";
            } else {
                compact.push_back(character);
            }
        }
        while (compact.size() >= 3 && compact.compare(compact.size() - 3, 3, " | ") == 0) {
            compact.resize(compact.size() - 3);
        }
        WriteLineLocked(LogLevel::Info, "environment: " + compact);

        const unsigned hang_timeout = options.detect_hangs ? options.hang_timeout_ms : 0u;
        const unsigned resource_seconds = options.resource_interval_seconds;
        if (hang_timeout > 0 || resource_seconds > 0) {
            PrepareWatchdog();
            g_state.watchdog = std::thread(RunWatchdog, hang_timeout, resource_seconds);
        }
        return Result<void>::Ok();
    } catch (...) {
        return Result<void>::Fail(
            Error{ErrorCode::PlatformFailure, "diagnostics start failed"});
    }
}

void StopDiagnostics() noexcept {
    std::thread watchdog;
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        if (g_state.file == nullptr) {
            return;
        }
        WriteLineLocked(LogLevel::Info, "diagnostics stopped");
        CloseLogFile();
        // The header promises an empty directory once diagnostics are stopped.
        g_state.directory_utf8.clear();
        g_state.directory_wide.clear();
        if (g_state.capture_crashes) {
            g_state.capture_crashes = false;
            ::SetUnhandledExceptionFilter(nullptr);
            if (g_state.veh_handle != nullptr) {
                ::RemoveVectoredExceptionHandler(g_state.veh_handle);
                g_state.veh_handle = nullptr;
            }
        }
        if (g_state.watchdog.joinable()) {
            watchdog = std::move(g_state.watchdog);
        }
    } catch (...) {
    }
    RequestWatchdogStop();
    if (watchdog.joinable()) {
        watchdog.join();
    }
}

void LogMessage(LogLevel level, std::string_view message) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        if (g_state.file == nullptr) {
            std::string debug = "NopeUI [";
            debug += LevelName(level);
            debug += "] ";
            debug += message;
            ::OutputDebugStringA(debug.c_str());
            return;
        }
        WriteLineLocked(level, message);
    } catch (...) {
        ::OutputDebugStringA("NopeUI: log write failed\n");
    }
}

std::string DiagnosticsDirectory() noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        return g_state.directory_utf8;
    } catch (...) {
        return {};
    }
}

Result<std::string> WriteDump(std::string_view reason) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        if (g_state.directory_wide.empty()) {
            return Result<std::string>::Fail(
                Error{ErrorCode::InvalidState, "diagnostics are not started"});
        }

        const std::wstring path = CrashPath();
        if (!WriteMinidump(path.c_str(), nullptr)) {
            return Result<std::string>::Fail(
                Error{ErrorCode::PlatformFailure, "minidump cannot be written"});
        }

        std::u16string utf16;
        utf16.reserve(path.size());
        for (const wchar_t character : path) {
            utf16.push_back(static_cast<char16_t>(character));
        }
        auto utf8 = Utf16ToUtf8(utf16);
        if (!utf8.ok()) {
            return Result<std::string>::Fail(utf8.error());
        }

        std::string message = "manual minidump: ";
        message += utf8.value();
        if (!reason.empty()) {
            message += " (";
            message += reason;
            message += ")";
        }
        WriteLineLocked(LogLevel::Error, message);
        return Result<std::string>::Ok(std::move(utf8).value());
    } catch (...) {
        return Result<std::string>::Fail(
            Error{ErrorCode::PlatformFailure, "minidump cannot be written"});
    }
}


Result<std::string> ExportDiagnostics(std::string_view note) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        if (g_state.directory_wide.empty()) {
            return Result<std::string>::Fail(
                Error{ErrorCode::InvalidState, "diagnostics are not started"});
        }

        SYSTEMTIME now{};
        ::GetLocalTime(&now);
        wchar_t name[64]{};
        std::swprintf(
            name,
            std::size(name),
            L"diagnostics-%04u%02u%02u-%02u%02u%02u.zip",
            static_cast<unsigned>(now.wYear),
            static_cast<unsigned>(now.wMonth),
            static_cast<unsigned>(now.wDay),
            static_cast<unsigned>(now.wHour),
            static_cast<unsigned>(now.wMinute),
            static_cast<unsigned>(now.wSecond));
        const std::wstring path = g_state.directory_wide + L"\\" + name;

        std::vector<ZipInput> inputs;
        if (!CollectDiagnosticFiles(g_state.directory_wide, inputs)) {
            return Result<std::string>::Fail(
                Error{ErrorCode::PlatformFailure, "diagnostic directory cannot be read"});
        }

        std::string environment = EnvironmentSummaryInternal();
        environment += "exported: ";
        environment += Timestamp();
        environment += "\n";
        if (!note.empty()) {
            environment += "note: ";
            environment += note;
            environment += "\n";
        }

        ZipInput environment_entry;
        environment_entry.name = "environment.txt";
        environment_entry.data.assign(environment.begin(), environment.end());
        inputs.push_back(std::move(environment_entry));

        if (!WriteArchive(path, inputs)) {
            return Result<std::string>::Fail(
                Error{ErrorCode::PlatformFailure, "diagnostic archive cannot be written"});
        }

        const std::string utf8_path = WideToUtf8(path);
        WriteLineLocked(LogLevel::Info, "diagnostics exported: " + utf8_path);
        return Result<std::string>::Ok(utf8_path);
    } catch (...) {
        return Result<std::string>::Fail(
            Error{ErrorCode::PlatformFailure, "diagnostic archive cannot be written"});
    }
}

}  // namespace nopeui