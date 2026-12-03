#ifndef NOPEUI_BASE_DIAGNOSTIC_ENVIRONMENT_H_
#define NOPEUI_BASE_DIAGNOSTIC_ENVIRONMENT_H_

#include <string>

namespace nopeui {

// Multi-line snapshot: version, OS build, architecture, DPI, monitors,
// session, memory, handle counts, and the command line.
std::string EnvironmentSummary() noexcept;

}  // namespace nopeui

#endif  // NOPEUI_BASE_DIAGNOSTIC_ENVIRONMENT_H_
