// windows: lifetime, surface, present and observers.

#include "nopeui_c_internal.h"

using namespace nopeui_c_detail;

extern "C" {

nopeui_result nopeui_window_create(const nopeui_window_desc* desc, nopeui_window* window) {
    if (desc == nullptr || window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "descriptor and output are required");
    }
    auto* created = new (std::nothrow) nopeui_window_s();
    if (created == nullptr) {
        return Fail(NOPEUI_ERROR_OUT_OF_MEMORY, "cannot allocate the window");
    }
    const nopeui_str title =
        ReadField<nopeui_str>(desc, desc->size, offsetof(nopeui_window_desc, title),
                              nopeui_str{});
    created->title = Widen(title);
    const double width =
        ReadField<double>(desc, desc->size, offsetof(nopeui_window_desc, width), 800.0);
    const double height =
        ReadField<double>(desc, desc->size, offsetof(nopeui_window_desc, height), 600.0);
    created->width = width > 0.0 ? width : 800.0;
    created->height = height > 0.0 ? height : 600.0;
    g_windows.push_back(created);
    *window = created;
    return Succeed();
}

nopeui_result nopeui_window_set_content(nopeui_window window, nopeui_node content) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    Ref<Element> next;
    if (content != nullptr) {
        next = Ref<Element>(ToElement(content));
    }
    // The layer root holds the old content, so it cannot survive a new tree.
    window->overlay.Reset();
    window->content = next;
    return Succeed();
}

nopeui_node nopeui_window_content(nopeui_window window) {
    if (window == nullptr || !window->content) {
        return nullptr;
    }
    return ToNode(window->content.Get());
}

nopeui_result nopeui_window_show(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->shown = true;
    // The first show is what creates and presents a native surface. A headless
    // backend has no native window to show, so it paints on demand instead.
    if (g_platform != nullptr &&
        (g_platform->capabilities & NOPEUI_CAP_HEADLESS_SURFACE) == 0) {
        return RenderWindow(window);
    }
    return Succeed();
}

nopeui_result nopeui_window_set_title(nopeui_window window, nopeui_str title) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->title = Widen(title);
    return Succeed();
}

nopeui_result nopeui_window_invalidate(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (!window->shown) {
        return Succeed();
    }
    return RenderWindow(window);
}

nopeui_result nopeui_window_close(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (window->surface != nullptr && g_platform != nullptr &&
        g_platform->surface != nullptr) {
        g_platform->surface->destroy(g_platform->backend, window->surface);
        window->surface = nullptr;
    }
    DismissPopupLayer(window);
    window->overlay.Reset();
    window->content = Ref<Element>();
    for (auto it = g_popups.begin(); it != g_popups.end();) {
        it = it->second == window ? g_popups.erase(it) : std::next(it);
    }
    g_windows.erase(std::remove(g_windows.begin(), g_windows.end(), window),
                    g_windows.end());
    delete window;
    return Succeed();
}

nopeui_result nopeui_window_run(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    if (g_platform != nullptr && g_platform->loop != nullptr &&
        g_platform->loop->run != nullptr) {
        return g_platform->loop->run(g_platform->backend);
    }
    return RenderWindow(window);
}

nopeui_result nopeui_window_close_popup(nopeui_window window) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    // A headless window hosts the layer inside the ABI, so it can always
    // dismiss: with no popup open the call is a no-op.
    if (HeadlessBackend()) {
        DismissPopupLayer(window);
        return Succeed();
    }
    if (window->surface != nullptr && SurfaceHasClosePopup() &&
        g_platform->surface->close_popup != nullptr) {
        return static_cast<nopeui_result>(
            g_platform->surface->close_popup(g_platform->backend, window->surface));
    }
    return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                "the surface has no popup layer to dismiss");
}

void* nopeui_window_native(nopeui_window window) {
    if (window == nullptr || window->surface == nullptr ||
        !SurfaceHasNativeHandle() || g_platform->surface->native_handle == nullptr) {
        return nullptr;
    }
    return g_platform->surface->native_handle(g_platform->backend, window->surface);
}

void nopeui_quit(void) {}

nopeui_result nopeui_window_on_close(nopeui_window window, nopeui_event_fn callback,
                                     void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    // Nothing can close an offscreen window, so the handler is accepted but
    // never raised. It is kept for API symmetry with the windowed backend.
    static_cast<void>(callback);
    static_cast<void>(user);
    return Succeed();
}

nopeui_result nopeui_window_on_input(nopeui_window window, nopeui_input_fn callback,
                                     void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->input = callback;
    window->input_user = user;
    return Succeed();
}

nopeui_result nopeui_window_on_accessible(nopeui_window window,
                                          nopeui_accessible_fn callback, void* user) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    window->accessible = callback;
    window->accessible_user = user;
    return Succeed();
}

nopeui_result nopeui_window_render_png(nopeui_window window, nopeui_str path) {
    if (window == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window must not be null");
    }
    const nopeui_result rendered = RenderWindow(window);
    if (rendered != NOPEUI_OK) {
        return rendered;
    }
    const std::string utf8 = Utf8FromWide(Widen(path));
    if (utf8.empty()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "path must not be empty");
    }
    auto* surface = nopeui::abi::OffscreenSurfaceOf(window->surface);
    if (surface == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED, "the backend surface is not readable");
    }
    if (!surface->SavePng(utf8).ok()) {
        return Fail(NOPEUI_ERROR_INTERNAL, "cannot write the image");
    }
    return Succeed();
}


}  // extern "C"
