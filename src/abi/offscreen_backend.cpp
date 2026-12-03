#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <wincodec.h>

#include "offscreen_backend.h"

#include <memory>
#include <new>

#include "nopeui/graphics/offscreen.h"

#include "surface_holder.h"

namespace {

nopeui_result CreateSurface(void* /*backend*/, const nopeui_surface_desc* desc,
                            nopeui_surface* out) {
    if (desc == nullptr || out == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    const double scale = desc->scale > 0.0 ? desc->scale : 1.0;
    const int width = static_cast<int>(desc->width * scale);
    const int height = static_cast<int>(desc->height * scale);
    if (width <= 0 || height <= 0) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    auto created = nopeui::graphics::OffscreenSurface::Create(
        width, height, static_cast<float>(96.0 * scale));
    if (!created.ok()) {
        return NOPEUI_ERROR_INTERNAL;
    }
    auto* holder = new (std::nothrow) nopeui_surface_s();
    if (holder == nullptr) {
        return NOPEUI_ERROR_OUT_OF_MEMORY;
    }
    holder->offscreen = std::move(created.value());
    *out = holder;
    return NOPEUI_OK;
}

void DestroySurface(void* /*backend*/, nopeui_surface surface) {
    delete surface;
}

nopeui_result ResizeSurface(void* /*backend*/, nopeui_surface surface, double width,
                            double height, double scale) {
    if (surface == nullptr || width <= 0.0 || height <= 0.0) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    const double ratio = scale > 0.0 ? scale : 1.0;
    auto recreated = nopeui::graphics::OffscreenSurface::Create(
        static_cast<int>(width * ratio), static_cast<int>(height * ratio),
        static_cast<float>(96.0 * ratio));
    if (!recreated.ok()) {
        return NOPEUI_ERROR_INTERNAL;
    }
    surface->offscreen = std::move(recreated.value());
    return NOPEUI_OK;
}

// Painting already happened into the surface, so presenting only means the
// host may read the pixels back.
nopeui_result PresentSurface(void* /*backend*/, nopeui_surface /*surface*/,
                             const nopeui_draw_list* /*list*/,
                             const nopeui_frame* /*frame*/) {
    return NOPEUI_OK;
}

nopeui_result ReadPixels(void* /*backend*/, nopeui_surface surface, uint8_t* pixels,
                         size_t stride, uint32_t width, uint32_t height) {
    if (surface == nullptr || surface->offscreen == nullptr || pixels == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    if (static_cast<int>(width) != surface->offscreen->Width() ||
        static_cast<int>(height) != surface->offscreen->Height()) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    IWICBitmap* bitmap = surface->offscreen->WicBitmap();
    if (bitmap == nullptr) {
        return NOPEUI_ERROR_STATE;
    }
    WICRect rect{0, 0, static_cast<INT>(width), static_cast<INT>(height)};
    const HRESULT copied =
        bitmap->CopyPixels(&rect, static_cast<UINT>(stride),
                           static_cast<UINT>(stride * height), pixels);
    return SUCCEEDED(copied) ? NOPEUI_OK : NOPEUI_ERROR_INTERNAL;
}

nopeui_result RunLoop(void* /*backend*/) {
    return NOPEUI_OK;
}

nopeui_result Wake(void* /*backend*/) {
    return NOPEUI_OK;
}

nopeui_result RequestFrame(void* /*backend*/, nopeui_surface /*surface*/) {
    return NOPEUI_OK;
}

double RefreshRate(void* /*backend*/, nopeui_surface /*surface*/) {
    return 60.0;
}

const nopeui_platform_surface kSurface{
    sizeof(nopeui_platform_surface), CreateSurface, DestroySurface, ResizeSurface,
    PresentSurface, ReadPixels, nullptr, nullptr, nullptr};

const nopeui_platform_loop kLoop{sizeof(nopeui_platform_loop), RunLoop, Wake,
                                 RequestFrame, RefreshRate};

const nopeui_platform kPlatform{
    sizeof(nopeui_platform), NOPEUI_PLATFORM_VERSION,
    NOPEUI_CAP_SURFACE | NOPEUI_CAP_HEADLESS_SURFACE, "offscreen", nullptr, &kSurface,
    nullptr, nullptr, nullptr, nullptr, nullptr, &kLoop};

}  // namespace

namespace nopeui::abi {

const nopeui_platform* BuiltinOffscreenPlatform() noexcept {
    return &kPlatform;
}

graphics::OffscreenSurface* OffscreenSurfaceOf(nopeui_surface surface) noexcept {
    return surface == nullptr ? nullptr : surface->offscreen.get();
}

}  // namespace nopeui::abi
