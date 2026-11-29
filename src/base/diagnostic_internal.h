#ifndef NOPEUI_BASE_DIAGNOSTIC_INTERNAL_H_
#define NOPEUI_BASE_DIAGNOSTIC_INTERNAL_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <cstddef>
#include <cstdio>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "nopeui/base/diagnostic.h"

namespace nopeui::diagnostic_detail {

// The one diagnostics state. The log unit defines it and every other unit
// reaches the same instance through this declaration, so a single lock guards
// the log file and the directory it lives in.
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

extern State g_state;

// Defined by the log unit.
std::string_view LevelName(LogLevel level) noexcept;
std::string Timestamp();
std::wstring LogPath(unsigned index);
std::FILE* OpenLogFile(const std::wstring& path) noexcept;
void CloseLogFile() noexcept;
void WriteLineLocked(LogLevel level, std::string_view message);
bool CreateDirectoryTree(const std::wstring& path) noexcept;
Result<std::wstring> ResolveDirectory(std::string_view directory);

inline std::string WideToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = static_cast<int>(text.size());
    const int bytes = ::WideCharToMultiByte(
        CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return {};
    }
    std::string output(static_cast<std::size_t>(bytes), '\0');
    ::WideCharToMultiByte(
        CP_UTF8, 0, text.data(), length, output.data(), bytes, nullptr, nullptr);
    return output;
}

// One file that goes into a diagnostics archive.
struct ZipInput {
    std::string name;
    std::vector<unsigned char> data;
};

// Defined by the diagnostics unit for the crash unit; both are read on the
// faulting thread, so neither takes the logging lock.
bool CrashCaptureActive() noexcept;
const std::wstring& CrashDirectory() noexcept;

// Defined by the crash unit.
void SetCrashLogPath(const std::wstring& path) noexcept;
bool BuildDumpPath(const wchar_t* prefix, wchar_t* path, std::size_t capacity) noexcept;
std::wstring CrashPath();
bool WriteMinidump(const wchar_t* path, EXCEPTION_POINTERS* pointers) noexcept;
LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* pointers) noexcept;
LONG WINAPI OnFirstChanceException(EXCEPTION_POINTERS* pointers) noexcept;

// Defined by the watchdog unit.
void PrepareWatchdog() noexcept;
void RunWatchdog(unsigned hang_timeout_ms, unsigned resource_seconds);
void RequestWatchdogStop() noexcept;

// Defined by the environment unit.
std::string ResourceSummary();
std::string EnvironmentSummaryInternal();

// Defined by the archive unit.
bool ReadFileBytes(const std::wstring& path, std::vector<unsigned char>& data);
bool CollectDiagnosticFiles(
    const std::wstring& directory,
    std::vector<ZipInput>& inputs);
bool WriteArchive(const std::wstring& path, const std::vector<ZipInput>& inputs);

}  // namespace nopeui::diagnostic_detail

#endif  // NOPEUI_BASE_DIAGNOSTIC_INTERNAL_H_
