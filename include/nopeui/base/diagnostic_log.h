#ifndef NOPEUI_BASE_DIAGNOSTIC_LOG_H_
#define NOPEUI_BASE_DIAGNOSTIC_LOG_H_

#include <string_view>

namespace nopeui {

enum class LogLevel {
    Trace = 0,
    Info = 1,
    Warning = 2,
    Error = 3,
    Fatal = 4,
};

// Appends one line with a local timestamp. Silent when diagnostics are not
// started; the text still goes to the debugger through OutputDebugString.
void LogMessage(LogLevel level, std::string_view message) noexcept;

}  // namespace nopeui

#endif  // NOPEUI_BASE_DIAGNOSTIC_LOG_H_
