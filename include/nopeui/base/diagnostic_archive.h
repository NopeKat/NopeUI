#ifndef NOPEUI_BASE_DIAGNOSTIC_ARCHIVE_H_
#define NOPEUI_BASE_DIAGNOSTIC_ARCHIVE_H_

#include <string>
#include <string_view>

#include "nopeui/base/result.h"

namespace nopeui {

// Zips diagnostics.log with its rotated files, every dump in the directory,
// and a freshly written environment.txt. Returns the UTF-8 path of the archive.
Result<std::string> ExportDiagnostics(std::string_view note = {}) noexcept;

}  // namespace nopeui

#endif  // NOPEUI_BASE_DIAGNOSTIC_ARCHIVE_H_
