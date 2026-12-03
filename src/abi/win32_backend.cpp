#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "win32_backend.h"

#include <cstring>
#include <new>
#include <vector>

#include "nopeui/platform/window.h"

#include "surface_holder.h"

namespace {

// Every live hosted window, so wake and request-frame can reach one without a
// per-call backend pointer.
std::vector<nopeui_surface>& LiveSurfaces() {
    static std::vector<nopeui_surface> surfaces;
    return surfaces;
}

std::u16string_view TitleOf(const nopeui_surface_desc* desc) {
    if (desc->title.size == 0 || desc->title.data == nullptr) {
        return std::u16string_view();
    }
    return std::u16string_view(reinterpret_cast<const char16_t*>(desc->title.data),
                               desc->title.size);
}

nopeui_result CreateSurface(void* /*backend*/, const nopeui_surface_desc* desc,
                            nopeui_surface* out) {
    if (desc == nullptr || out == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    const double scale = desc->scale > 0.0 ? desc->scale : 1.0;
    const int width = static_cast<int>(desc->width > 0.0 ? desc->width : 800.0);
    const int height = static_cast<int>(desc->height > 0.0 ? desc->height : 600.0);
    auto created = nopeui::Window::Create(
        static_cast<int>(width * scale / (scale > 0.0 ? scale : 1.0)), height,
        TitleOf(desc));
    if (!created.ok()) {
        return NOPEUI_ERROR_INTERNAL;
    }
    auto* holder = new (std::nothrow) nopeui_surface_s();
    if (holder == nullptr) {
        return NOPEUI_ERROR_OUT_OF_MEMORY;
    }
    holder->host = created.value();
    LiveSurfaces().push_back(holder);
    *out = holder;
    return NOPEUI_OK;
}

void DestroySurface(void* /*backend*/, nopeui_surface surface) {
    if (surface == nullptr) {
        return;
    }
    auto& live = LiveSurfaces();
    for (auto it = live.begin(); it != live.end(); ++it) {
        if (*it == surface) {
            live.erase(it);
            break;
        }
    }
    if (surface->host.Get() != nullptr) {
        surface->host->Close();
        surface->host = nopeui::Ref<nopeui::Window>();
    }
    delete surface;
}

nopeui_result ResizeSurface(void* /*backend*/, nopeui_surface surface, double width,
                            double height, double /*scale*/) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    // The hosted window tracks its own size; resize only refreshes the frame.
    surface->host->RenderFrame();
    (void)width;
    (void)height;
    return NOPEUI_OK;
}

// Translates what the hosted window dispatches into the packet the engine
// handed over, so the presentation-owning backend stays on the ABI side.
void Relay(void* user, const nopeui::Window::Event& event) {
    auto* surface = static_cast<nopeui_surface>(user);
    if (surface == nullptr || surface->sink == nullptr) {
        return;
    }
    nopeui_engine_event packet = NOPEUI_ENGINE_EVENT_INIT;
    if (event.kind == nopeui::Window::Event::Kind::Input) {
        packet.kind = NOPEUI_ENGINE_EVENT_INPUT;
        packet.input = event.input;
        packet.x = event.x;
        packet.y = event.y;
        packet.key = event.key;
        packet.wheel = event.wheel;
    } else {
        packet.kind = NOPEUI_ENGINE_EVENT_ACCESSIBILITY;
        packet.element = reinterpret_cast<nopeui_node>(event.element);
        packet.action = event.action;
    }
    surface->sink(surface->sink_user, &packet);
}

nopeui_result AttachSurface(void* /*backend*/, nopeui_surface surface,
                            nopeui_node content, nopeui_engine_event_fn sink,
                            void* sink_user) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    auto& host = *surface->host.Get();
    if (content != nullptr) {
        auto* element = reinterpret_cast<nopeui::Element*>(content);
        if (host.Content() != element) {
            host.SetContent(nopeui::Ref<nopeui::Element>(element));
        }
    }
    surface->sink = sink;
    surface->sink_user = sink_user;
    host.SetObserver(sink == nullptr ? nullptr : &Relay, sink == nullptr ? nullptr : surface);
    return NOPEUI_OK;
}

nopeui_result PresentSurface(void* /*backend*/, nopeui_surface surface,
                             const nopeui_draw_list* /*list*/,
                             const nopeui_frame* /*frame*/) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    auto& host = *surface->host.Get();
    // A host window is the only thing still holding the frame back here; the
    // window layer owns pacing from this point on.
    if (!host.IsVisible()) {
        host.Show();
    }
    host.RenderFrame();
    return NOPEUI_OK;
}

nopeui_result ReadPixels(void* /*backend*/, nopeui_surface /*surface*/,
                         uint8_t* /*pixels*/, size_t /*stride*/, uint32_t /*width*/,
                         uint32_t /*height*/) {
    // A native window presents through composition; capture is not part of the
    // backend contract.
    return NOPEUI_ERROR_NOT_SUPPORTED;
}

nopeui_result RunLoop(void* /*backend*/) {
    auto result = nopeui::RunMessageLoop();
    return result.ok() ? NOPEUI_OK : NOPEUI_ERROR_STATE;
}

nopeui_result Wake(void* /*backend*/) {
    for (auto* surface : LiveSurfaces()) {
        if (surface->host.Get() != nullptr) {
            PostMessageW(surface->host->Handle(), WM_NULL, 0, 0);
            return NOPEUI_OK;
        }
    }
    return NOPEUI_ERROR_STATE;
}

// The ABI paints into the hosted window before asking for a frame, so a
// request is just a fresh present.
nopeui_result RequestFrame(void* /*backend*/, nopeui_surface surface) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return NOPEUI_ERROR_STATE;
    }
    surface->host->RenderFrame();
    return NOPEUI_OK;
}

double RefreshRate(void* /*backend*/, nopeui_surface /*surface*/) {
    return 60.0;
}

nopeui_result ClosePopup(void* /*backend*/, nopeui_surface surface) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    surface->host->ClosePopup();
    return NOPEUI_OK;
}

void* NativeHandle(void* /*backend*/, nopeui_surface surface) {
    if (surface == nullptr || surface->host.Get() == nullptr) {
        return nullptr;
    }
    return surface->host->Handle();
}

const nopeui_platform_surface kSurface{
    sizeof(nopeui_platform_surface), CreateSurface, DestroySurface, ResizeSurface,
    PresentSurface, ReadPixels, AttachSurface, ClosePopup, NativeHandle};

const nopeui_platform_loop kLoop{sizeof(nopeui_platform_loop), RunLoop, Wake,
                                 RequestFrame, RefreshRate};

const nopeui_platform kPlatform{
    sizeof(nopeui_platform), NOPEUI_PLATFORM_VERSION,
    NOPEUI_CAP_SURFACE | NOPEUI_CAP_INPUT | NOPEUI_CAP_TEXT |
        NOPEUI_CAP_ACCESSIBILITY | NOPEUI_CAP_SHELL,
    "win32", nullptr, &kSurface, nullptr, nullptr, nullptr, nullptr, nullptr, &kLoop};

}  // namespace

namespace nopeui::abi {

const nopeui_platform* BuiltinWin32Platform() noexcept {
    return &kPlatform;
}

}  // namespace nopeui::abi
