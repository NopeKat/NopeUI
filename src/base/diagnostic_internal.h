#ifndef NOPEUI_BASE_DIAGNOSTIC_INTERNAL_H_
#define NOPEUI_BASE_DIAGNOSTIC_INTERNAL_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <string>
#include <string_view>
#include <vector>

namespace nopeui::diagnostic_detail {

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
