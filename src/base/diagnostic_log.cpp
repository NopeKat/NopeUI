#include "nopeui/base/diagnostic.h"

#include <Windows.h>

#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>

#include "nopeui/base/strings.h"

#include "diagnostic_internal.h"

using namespace nopeui::diagnostic_detail;

namespace {

constexpr std::size_t kMaximumPathLength = 32768;

}  // namespace

namespace nopeui::diagnostic_detail {

// The one diagnostics state: the log file, the directory it lives in, the
// rotation limits and the crash and watchdog handles that outlive a restart.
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

}  // namespace nopeui::diagnostic_detail
