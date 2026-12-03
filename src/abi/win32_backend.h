#ifndef NOPEUI_ABI_WIN32_BACKEND_H_
#define NOPEUI_ABI_WIN32_BACKEND_H_

#include "nopeui/platform/window.h"
#include "nopeui_c/platform.h"

namespace nopeui::abi {

// Native Windows backend: one hosted nopeui::Window per surface, so input,
// popups and the message loop come straight from the platform layer.
const nopeui_platform* BuiltinWin32Platform() noexcept;

// The window behind a surface, or null when the surface is offscreen.
Window* HostWindowOf(nopeui_surface surface) noexcept;

}  // namespace nopeui::abi

#endif  // NOPEUI_ABI_WIN32_BACKEND_H_
