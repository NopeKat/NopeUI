#ifndef NOPEUI_ABI_SURFACE_HOLDER_H_
#define NOPEUI_ABI_SURFACE_HOLDER_H_

#include <memory>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/platform/window.h"
#include "nopeui_c/platform.h"

// One surface record shared by every built-in backend. Exactly one of the two
// members is set: an offscreen target, or a hosted native window. The sink is
// filled when the engine attaches a tree to a backend that presents itself.
struct nopeui_surface_s {
    std::unique_ptr<nopeui::graphics::OffscreenSurface> offscreen;
    nopeui::Ref<nopeui::Window> host;
    nopeui_engine_event_fn sink = nullptr;
    void* sink_user = nullptr;
};

#endif  // NOPEUI_ABI_SURFACE_HOLDER_H_
