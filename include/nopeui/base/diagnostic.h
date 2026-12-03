#ifndef NOPEUI_BASE_DIAGNOSTIC_H_
#define NOPEUI_BASE_DIAGNOSTIC_H_

#include <cstddef>
#include <string>
#include <string_view>

#include "nopeui/base/diagnostic_archive.h"
#include "nopeui/base/diagnostic_crash.h"
#include "nopeui/base/diagnostic_environment.h"
#include "nopeui/base/diagnostic_log.h"
#include "nopeui/base/result.h"

// Diagnostics is layered: a caller that only writes lines includes
// <nopeui/base/diagnostic_log.h>, one that only dumps includes the crash
// header, and this umbrella adds the session that ties them together.

namespace nopeui {

struct DiagnosticOptions {
    // UTF-8 directory for the log and the dumps. Empty picks
    // %LOCALAPPDATA%\NopeUI\diagnostics.
    std::string directory;
    // The current log rolls to diagnostics.1.log once it reaches this size.
    std::size_t max_file_bytes = 2u * 1024u * 1024u;
    // Rotated files kept besides the current diagnostics.log.
    unsigned max_files = 3;
    // Installs the crash capture: a minidump on a fatal exception.
    bool capture_crashes = true;
    // Watches the windows of this process and dumps once when the UI thread
    // stops answering. A zero hang_timeout_ms turns the watch off.
    bool detect_hangs = true;
    unsigned hang_timeout_ms = 500;
    // Seconds between resource lines (GDI and USER handles, working set).
    // Zero turns the sampler off.
    unsigned resource_interval_seconds = 300;
};

// Creates the directory, opens diagnostics.log, writes a start line, and
// optionally installs the crash filter. Everything stays local: no telemetry,
// no upload. Calling it again while it is running returns Ok without changing
// anything; call StopDiagnostics first to switch directories.
Result<void> StartDiagnostics(DiagnosticOptions options = {}) noexcept;

// Writes a stop line, closes the log, and removes the crash filter.
void StopDiagnostics() noexcept;

// The active directory in UTF-8, empty when diagnostics are not started.
std::string DiagnosticsDirectory() noexcept;

}  // namespace nopeui

#endif  // NOPEUI_BASE_DIAGNOSTIC_H_
