#ifndef NOPEUI_BASE_DIAGNOSTIC_CRASH_H_
#define NOPEUI_BASE_DIAGNOSTIC_CRASH_H_

#include <string>
#include <string_view>

#include "nopeui/base/result.h"

namespace nopeui {

// Writes a minidump by hand, for a report the user chooses to export, and
// records it in the log. Returns the UTF-8 path of the dump.
Result<std::string> WriteDump(std::string_view reason) noexcept;

}  // namespace nopeui

#endif  // NOPEUI_BASE_DIAGNOSTIC_CRASH_H_
