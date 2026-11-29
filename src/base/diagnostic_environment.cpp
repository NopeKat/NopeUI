#include "nopeui/base/diagnostic.h"

#include <Windows.h>
#include <psapi.h>

#include <cstdio>
#include <iterator>
#include <string>

#include "nopeui/base/version.h"

#include "diagnostic_internal.h"

using namespace nopeui::diagnostic_detail;

namespace {
struct OsVersionInfo {
    DWORD size;
    DWORD major;
    DWORD minor;
    DWORD build;
    DWORD platform;
    wchar_t service_pack[128];
};

bool QueryOsVersion(OsVersionInfo& info) noexcept {
    info = {};
    info.size = static_cast<DWORD>(sizeof(info));
    const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    using Function = LONG(WINAPI*)(OsVersionInfo*);
    const Function function = ntdll != nullptr
                                  ? reinterpret_cast<Function>(::GetProcAddress(ntdll, "RtlGetVersion"))
                                  : nullptr;
    return function != nullptr && function(&info) == 0;
}

BOOL CALLBACK CountMonitor(HMONITOR, HDC, LPRECT, LPARAM parameter) {
    int* count = reinterpret_cast<int*>(parameter);
    ++*count;
    return TRUE;
}

}  // namespace

namespace nopeui::diagnostic_detail {

std::string ResourceSummary() {
    const DWORD gdi = ::GetGuiResources(::GetCurrentProcess(), GR_GDIOBJECTS);
    const DWORD user = ::GetGuiResources(::GetCurrentProcess(), GR_USEROBJECTS);
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = static_cast<DWORD>(sizeof(counters));
    ::GetProcessMemoryInfo(
        ::GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
        static_cast<DWORD>(sizeof(counters)));

    char text[144]{};
    std::snprintf(
        text,
        std::size(text),
        "gdi %lu, user %lu, working %llu MB, private %llu MB",
        static_cast<unsigned long>(gdi),
        static_cast<unsigned long>(user),
        static_cast<unsigned long long>(counters.WorkingSetSize / (1024ull * 1024ull)),
        static_cast<unsigned long long>(counters.PrivateUsage / (1024ull * 1024ull)));
    return text;
}

std::string EnvironmentSummaryInternal() {
    std::string summary;
    summary += "nopeui: ";
    summary += nopeui::VersionString();
    summary += "\n";

    OsVersionInfo os{};
    summary += "os: ";
    if (QueryOsVersion(os)) {
        summary += std::to_string(os.major);
        summary += ".";
        summary += std::to_string(os.minor);
        summary += ".";
        summary += std::to_string(os.build);
        if (os.service_pack[0] != L'\0') {
            summary += " ";
            summary += WideToUtf8(os.service_pack);
        }
    } else {
        summary += "unknown";
    }
#if defined(_M_ARM64)
    summary += " (arm64)";
#elif defined(_M_X64)
    summary += " (x64)";
#else
    summary += " (x86)";
#endif
    summary += "\n";

    int monitors = 0;
    ::EnumDisplayMonitors(nullptr, nullptr, &CountMonitor, reinterpret_cast<LPARAM>(&monitors));
    summary += "display: dpi ";
    summary += std::to_string(::GetDpiForSystem());
    summary += ", monitors ";
    summary += std::to_string(monitors);
    summary += ", primary ";
    summary += std::to_string(::GetSystemMetrics(SM_CXSCREEN));
    summary += "x";
    summary += std::to_string(::GetSystemMetrics(SM_CYSCREEN));
    summary += "\n";

    summary += "session: ";
    summary += ::GetSystemMetrics(SM_REMOTESESSION) != 0 ? "remote" : "local";
    summary += "\n";

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    ::GlobalMemoryStatusEx(&memory);
    summary += "memory: total ";
    summary += std::to_string(
        static_cast<unsigned long long>(memory.ullTotalPhys / (1024ull * 1024ull)));
    summary += " MB, ";
    summary += ResourceSummary();
    summary += "\n";

    std::string command = WideToUtf8(::GetCommandLineW());
    if (command.size() > 400) {
        command.resize(400);
        command += "...";
    }
    summary += "command: ";
    summary += command;
    summary += "\n";
    return summary;
}


}  // namespace nopeui::diagnostic_detail

namespace nopeui {

std::string EnvironmentSummary() noexcept {
    try {
        return EnvironmentSummaryInternal();
    } catch (...) {
        return {};
    }
}

}  // namespace nopeui
