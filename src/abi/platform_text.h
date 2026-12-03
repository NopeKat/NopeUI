// Binds a platform package's text stack to the engine's text shaper.
//
// The engine asks TextRun::Create for shaped runs; when the active platform
// offers text, those runs come from the package and paint through its draw
// entry instead of DirectWrite. Without it the built-in run stays in charge.
#ifndef NOPEUI_ABI_PLATFORM_TEXT_H_
#define NOPEUI_ABI_PLATFORM_TEXT_H_

#include "nopeui_c/platform.h"

namespace nopeui::abi {

void UsePlatformText(const nopeui_platform* platform) noexcept;
void ClearPlatformText() noexcept;

}  // namespace nopeui::abi

#endif  // NOPEUI_ABI_PLATFORM_TEXT_H_
