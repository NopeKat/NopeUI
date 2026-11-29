#include "nopeui/base/diagnostic.h"

#include <Windows.h>
#include <dbghelp.h>
#include <strsafe.h>

#include <cstdio>
#include <iterator>
#include <string>

#include "diagnostic_internal.h"

using namespace nopeui::diagnostic_detail;

namespace {

constexpr std::size_t kMaximumPathLength = 32768;

wchar_t g_log_path[kMaximumPathLength]{};
LONG g_crash_guard = 0;

}  // namespace

namespace nopeui::diagnostic_detail {

// The log path is handed over once on start up so the crash path can append
// its last line with plain Win32, without touching the logging state.
void SetCrashLogPath(const std::wstring& path) noexcept {
    std::swprintf(g_log_path, kMaximumPathLength, L"%ls", path.c_str());
}

bool BuildDumpPath(const wchar_t* prefix, wchar_t* path, std::size_t capacity) noexcept {
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    return SUCCEEDED(::StringCchPrintfW(
        path,
        capacity,
        L"%s\\%s-%04u%02u%02u-%02u%02u%02u.dmp",
        CrashDirectory().c_str(),
        prefix,
        static_cast<unsigned>(now.wYear),
        static_cast<unsigned>(now.wMonth),
        static_cast<unsigned>(now.wDay),
        static_cast<unsigned>(now.wHour),
        static_cast<unsigned>(now.wMinute),
        static_cast<unsigned>(now.wSecond)));
}

std::wstring CrashPath() {
    wchar_t path[512]{};
    if (!BuildDumpPath(L"crash", path, ARRAYSIZE(path))) {
        return {};
    }
    return path;
}

bool WriteMinidump(const wchar_t* path, EXCEPTION_POINTERS* pointers) noexcept {
    const HANDLE file = ::CreateFileW(
        path,
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    MINIDUMP_EXCEPTION_INFORMATION exception{};
    exception.ThreadId = ::GetCurrentThreadId();
    exception.ExceptionPointers = pointers;
    exception.ClientPointers = FALSE;
    const MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo);

    const BOOL written = ::MiniDumpWriteDump(
        ::GetCurrentProcess(),
        ::GetCurrentProcessId(),
        file,
        type,
        pointers != nullptr ? &exception : nullptr,
        nullptr,
        nullptr);
    ::CloseHandle(file);
    return written != FALSE;
}

void AppendCrashLogLine(DWORD code, bool dumped, DWORD dump_error) noexcept {
    if (g_log_path[0] == L'\0') {
        return;
    }
    const HANDLE log = ::CreateFileW(
        g_log_path,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (log == INVALID_HANDLE_VALUE) {
        return;
    }

    char line[200]{};
    int length = 0;
    if (dumped) {
        length = std::snprintf(
            line,
            std::size(line),
            "nopeui [fatal] unhandled exception 0x%08X, minidump written\n",
            static_cast<unsigned>(code));
    } else {
        length = std::snprintf(
            line,
            std::size(line),
            "nopeui [fatal] unhandled exception 0x%08X, minidump failed (%lu)\n",
            static_cast<unsigned>(code),
            static_cast<unsigned long>(dump_error));
    }
    if (length > 0) {
        DWORD ignored = 0;
        ::WriteFile(log, line, static_cast<DWORD>(length), &ignored, nullptr);
    }
    ::CloseHandle(log);
}

bool IsCrashCode(DWORD code) noexcept {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_IN_PAGE_ERROR:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_NONCONTINUABLE_EXCEPTION:
        case EXCEPTION_PRIV_INSTRUCTION:
            return true;
        default:
            return false;
    }
}

// Writes one dump at most: the first-chance vector and the top-level filter
// can both arrive for the same exception.
bool CaptureCrash(EXCEPTION_POINTERS* pointers) noexcept {
    if (!CrashCaptureActive()) {
        return false;
    }
    if (pointers == nullptr || pointers->ExceptionRecord == nullptr) {
        return false;
    }
    if (::InterlockedCompareExchange(&g_crash_guard, 1, 0) != 0) {
        return false;
    }

    const DWORD code = pointers->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW) {
        AppendCrashLogLine(code, false, ERROR_STACK_OVERFLOW);
        return false;
    }

    wchar_t path[512]{};
    const bool built = BuildDumpPath(L"crash", path, ARRAYSIZE(path));
    const bool dumped = built && WriteMinidump(path, pointers);
    const DWORD dump_error = dumped
                                 ? 0u
                                 : (built ? ::GetLastError() : ERROR_INVALID_PARAMETER);

    AppendCrashLogLine(code, dumped, dump_error);
    return dumped;
}

LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* pointers) noexcept {
    return CaptureCrash(pointers) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

// Windows 11 builds do not always call the top-level filter for an access
// violation, so the dump is also taken on the first-chance path. The guard in
// CaptureCrash keeps a single dump and stops the handler from recursing.
LONG WINAPI OnFirstChanceException(EXCEPTION_POINTERS* pointers) noexcept {
    if (pointers == nullptr || pointers->ExceptionRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (!IsCrashCode(pointers->ExceptionRecord->ExceptionCode)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CaptureCrash(pointers);
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace nopeui::diagnostic_detail
