// Checks the logging and environment units through their internal entry points:
// level names, timestamps, log paths, directory creation, directory resolution,
// rotation, the no-file guard and the environment snapshot fields.

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "nopeui/base/diagnostic.h"

#include "base/diagnostic_internal.h"

#include "../test_check.h"

namespace {

namespace fs = std::filesystem;
using namespace nopeui::diagnostic_detail;

std::wstring TempDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    ::GetTempPathW(MAX_PATH, buffer);
    const std::wstring root(buffer);
    const std::wstring path =
        root + L"NopeUI-diagnostic-unit-" + std::to_wstring(::GetCurrentProcessId());
    ::CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

std::string ReadFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    return std::string((std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());
}

bool Contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

// Every level maps to its tag and an out of range value falls back to info.
bool LevelNames() {
    NOPEUI_CHECK(LevelName(nopeui::LogLevel::Trace) == "trace");
    NOPEUI_CHECK(LevelName(nopeui::LogLevel::Info) == "info");
    NOPEUI_CHECK(LevelName(nopeui::LogLevel::Warning) == "warning");
    NOPEUI_CHECK(LevelName(nopeui::LogLevel::Error) == "error");
    NOPEUI_CHECK(LevelName(nopeui::LogLevel::Fatal) == "fatal");
    NOPEUI_CHECK(LevelName(static_cast<nopeui::LogLevel>(99)) == "info");
    return true;
}

// The timestamp is the fixed width local form the log lines rely on.
bool TimestampShape() {
    const std::string stamp = Timestamp();
    NOPEUI_CHECK(stamp.size() == 23);
    NOPEUI_CHECK(stamp[4] == '-' && stamp[7] == '-');
    NOPEUI_CHECK(stamp[10] == ' ' && stamp[13] == ':' && stamp[16] == ':');
    NOPEUI_CHECK(stamp[19] == '.');
    return true;
}

// Log paths carry the directory and the rotation index.
bool Paths(const std::wstring& directory) {
    g_state.directory_wide = directory;
    const std::wstring current = LogPath(0);
    NOPEUI_CHECK(current == directory + L"\\diagnostics.log");
    const std::wstring rotated = LogPath(2);
    NOPEUI_CHECK(rotated == directory + L"\\diagnostics.2.log");
    g_state.directory_wide.clear();
    return true;
}

// Directory creation walks parents, accepts existing directories and refuses
// an empty path or a path held by a file.
bool DirectoryTree(const std::wstring& directory) {
    NOPEUI_CHECK(!CreateDirectoryTree(L""));
    const std::wstring nested = directory + L"\\a\\b\\c";
    NOPEUI_CHECK(CreateDirectoryTree(nested));
    NOPEUI_CHECK(fs::is_directory(fs::path(nested)));
    NOPEUI_CHECK(CreateDirectoryTree(nested));

    const std::wstring blocker = directory + L"\\blocker";
    {
        std::ofstream file(blocker, std::ios::binary);
        file << 'x';
    }
    NOPEUI_CHECK(!CreateDirectoryTree(blocker));
    std::error_code ignored;
    fs::remove(blocker, ignored);
    return true;
}

// An explicit directory is converted, and an empty one falls back to
// %LOCALAPPDATA%\NopeUI\diagnostics.
bool ResolveDirectories() {
    auto explicit_dir = ResolveDirectory("C:\\NopeUI\\explicit");
    NOPEUI_CHECK(explicit_dir.ok());
    NOPEUI_CHECK(explicit_dir.value() == L"C:\\NopeUI\\explicit");

    auto fallback = ResolveDirectory("");
    NOPEUI_CHECK(fallback.ok());
    NOPEUI_CHECK(!fallback.value().empty());
    NOPEUI_CHECK(fallback.value().size() > 19);
    NOPEUI_CHECK(
        fallback.value().compare(
            fallback.value().size() - 19, 19, L"\\NopeUI\\diagnostics") == 0);

    // A directory string that is not valid UTF-8 is refused.
    auto broken = ResolveDirectory(std::string("\xC3\x28", 2));
    NOPEUI_CHECK(!broken.ok());
    return true;
}

// Writing without an open file is ignored, and a small size limit rotates.
bool WritingAndRotation(const std::wstring& directory) {
    g_state.directory_wide = directory;
    CloseLogFile();
    WriteLineLocked(nopeui::LogLevel::Info, "no file yet");
    NOPEUI_CHECK(g_state.file == nullptr);

    g_state.max_file_bytes = 180;
    g_state.max_files = 2;
    g_state.file = OpenLogFile(LogPath(0));
    NOPEUI_CHECK(g_state.file != nullptr);
    for (int index = 0; index < 40; ++index) {
        char line[64] = {};
        std::snprintf(line, sizeof(line), "unit line %02d padding padding", index);
        WriteLineLocked(nopeui::LogLevel::Warning, line);
    }
    CloseLogFile();

    const fs::path current = fs::path(directory) / "diagnostics.log";
    const fs::path rotated = fs::path(directory) / "diagnostics.1.log";
    NOPEUI_CHECK(fs::exists(current));
    NOPEUI_CHECK(fs::exists(rotated));
    const std::string all_text = ReadFile(current) + ReadFile(rotated);
    NOPEUI_CHECK(Contains(all_text, "[warning] unit line 39"));

    // The oldest file falls off once the keep count is reached.
    const fs::path oldest = fs::path(directory) / "diagnostics.3.log";
    NOPEUI_CHECK(!fs::exists(oldest));

    g_state.max_file_bytes = 2u * 1024u * 1024u;
    g_state.max_files = 3;
    g_state.directory_wide.clear();
    return true;
}

// The environment snapshot carries one labelled line per field.
bool EnvironmentSnapshot() {
    const std::string summary = EnvironmentSummaryInternal();
    NOPEUI_CHECK(Contains(summary, "nopeui: "));
    NOPEUI_CHECK(Contains(summary, "os: "));
    NOPEUI_CHECK(Contains(summary, " (x64)"));
    NOPEUI_CHECK(Contains(summary, "display: dpi "));
    NOPEUI_CHECK(Contains(summary, "monitors "));
    NOPEUI_CHECK(Contains(summary, "session: "));
    NOPEUI_CHECK(Contains(summary, "memory: total "));
    NOPEUI_CHECK(Contains(summary, "gdi "));
    NOPEUI_CHECK(Contains(summary, "user "));
    NOPEUI_CHECK(Contains(summary, "command: "));
    NOPEUI_CHECK(!summary.empty() && summary.back() == '\n');

    const std::string resources = ResourceSummary();
    NOPEUI_CHECK(Contains(resources, "gdi "));
    NOPEUI_CHECK(Contains(resources, "working "));
    NOPEUI_CHECK(Contains(resources, "private "));

    // The public wrapper returns the same text, and an empty result is not
    // possible on a healthy process.
    const std::string public_summary = nopeui::EnvironmentSummary();
    NOPEUI_CHECK(public_summary == summary);
    return true;
}

}  // namespace

int main() {
    if (!LevelNames()) {
        return 1;
    }
    if (!TimestampShape()) {
        return 1;
    }
    const std::wstring temp = TempDirectory();
    if (!Paths(temp)) {
        return 1;
    }
    if (!DirectoryTree(temp)) {
        return 1;
    }
    if (!ResolveDirectories()) {
        return 1;
    }
    if (!WritingAndRotation(temp)) {
        return 1;
    }
    if (!EnvironmentSnapshot()) {
        return 1;
    }
    std::error_code ignored;
    fs::remove_all(fs::path(temp), ignored);
    return 0;
}
