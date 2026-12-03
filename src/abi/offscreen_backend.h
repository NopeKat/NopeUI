#ifndef NOPEUI_ABI_OFFSCREEN_BACKEND_H_
#define NOPEUI_ABI_OFFSCREEN_BACKEND_H_

#include "nopeui_c/platform.h"

namespace nopeui {
namespace graphics {
class OffscreenSurface;
}
}  // namespace nopeui

namespace nopeui::abi {

// The backend compiled into the library. It needs no window and no display, so
// the same code runs on a build machine.
const nopeui_platform* BuiltinOffscreenPlatform() noexcept;

// The engine paints straight into a Direct2D target, so the built-in backend
// exposes it in process. A backend in another module cannot do this and will
// have to hand over a draw list instead, which is still to be designed.
graphics::OffscreenSurface* OffscreenSurfaceOf(nopeui_surface surface) noexcept;

}  // namespace nopeui::abi

#endif  // NOPEUI_ABI_OFFSCREEN_BACKEND_H_
