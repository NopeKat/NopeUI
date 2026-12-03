#ifndef NOPEUI_ABI_WIN32_BACKEND_H_
#define NOPEUI_ABI_WIN32_BACKEND_H_

#include "nopeui/platform/window.h"
#include "nopeui_c/platform.h"

namespace nopeui::abi {

// Native Windows backend: one hosted nopeui::Window per surface, so input,
// popups and the message loop come straight from the platform layer.
const nopeui_platform* BuiltinWin32Platform() noexcept;

// The text packet the win32 backend advertises, exposed so a test can drive it
// against a render target without creating a native window.
const nopeui_platform_text* BuiltinWin32Text() noexcept;

}  // namespace nopeui::abi

#endif  // NOPEUI_ABI_WIN32_BACKEND_H_
