#include "fake_platform.h"

#include <cstdint>

#include "offscreen_backend.h"

namespace nopeui::test {
namespace {

// Every surface call goes to the built-in offscreen backend, so the engine
// paints into a real target while no desktop object exists.
const nopeui_platform* Host() noexcept {
    return nopeui::abi::BuiltinOffscreenPlatform();
}

int g_presents = 0;

nopeui_result Create(void* /*backend*/, const nopeui_surface_desc* desc,
                     nopeui_surface* surface) {
    const nopeui_platform* host = Host();
    return host->surface->create(host->backend, desc, surface);
}

void Destroy(void* /*backend*/, nopeui_surface surface) {
    const nopeui_platform* host = Host();
    host->surface->destroy(host->backend, surface);
}

nopeui_result Resize(void* /*backend*/, nopeui_surface surface, double width,
                     double height, double scale) {
    const nopeui_platform* host = Host();
    return host->surface->resize(host->backend, surface, width, height, scale);
}

nopeui_result Present(void* /*backend*/, nopeui_surface surface,
                      const nopeui_draw_list* list, const nopeui_frame* frame) {
    ++g_presents;
    const nopeui_platform* host = Host();
    return host->surface->present(host->backend, surface, list, frame);
}

nopeui_result ReadPixels(void* /*backend*/, nopeui_surface surface, uint8_t* pixels,
                         size_t stride, uint32_t width, uint32_t height) {
    const nopeui_platform* host = Host();
    return host->surface->read_pixels(host->backend, surface, pixels, stride, width,
                                      height);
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
    sizeof(nopeui_platform_surface), Create, Destroy, Resize, Present, ReadPixels};

const nopeui_platform_loop kLoop{
    sizeof(nopeui_platform_loop), RunLoop, Wake, RequestFrame, RefreshRate};

const nopeui_platform kPlatform{
    sizeof(nopeui_platform), NOPEUI_PLATFORM_VERSION,
    NOPEUI_CAP_SURFACE | NOPEUI_CAP_HEADLESS_SURFACE, "fake", nullptr, &kSurface,
    nullptr, nullptr, nullptr, nullptr, nullptr, &kLoop};

}  // namespace

const nopeui_platform* FakePlatform() noexcept {
    return &kPlatform;
}

int FakePresentCount() noexcept {
    return g_presents;
}

void FakeReset() noexcept {
    g_presents = 0;
}

}  // namespace nopeui::test
