#include "fake_platform.h"

#include <Windows.h>
#include <d2d1.h>
#include <d2d1helper.h>

#include <cstddef>
#include <cstdint>
#include <new>

#include "offscreen_backend.h"

namespace nopeui::test {
namespace {

// Every surface call goes to the built-in offscreen backend, so the engine
// paints into a real target while no desktop object exists.
const nopeui_platform* Host() noexcept {
    return nopeui::abi::BuiltinOffscreenPlatform();
}

int g_presents = 0;
int g_shapes = 0;
int g_draws = 0;
bool g_draw_saw_target = false;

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

// The text stack a package would bring: one advance for the whole line and a
// draw that leaves a mark, so a test can see the engine used it.
struct nopeui_text_run_s {
    std::size_t length = 0;
};

nopeui_result MeasureText(void* /*backend*/, const nopeui_font_desc* font,
                          nopeui_str text, double /*max_width*/,
                          nopeui_text_metrics* metrics) {
    if (font == nullptr || metrics == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    const double em = font->size_dip > 0.0 ? font->size_dip : 14.0;
    metrics->width = static_cast<double>(text.size) * em * 0.5;
    metrics->height = em * 1.35;
    metrics->ascent = em;
    metrics->descent = em * 0.35;
    metrics->line_gap = 0.0;
    metrics->glyph_count = static_cast<uint32_t>(text.size);
    return NOPEUI_OK;
}

nopeui_result ShapeText(void* /*backend*/, const nopeui_font_desc* /*font*/,
                        nopeui_str text, nopeui_text_run* run) {
    if (run == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    auto* created = new (std::nothrow) nopeui_text_run_s();
    if (created == nullptr) {
        return NOPEUI_ERROR_OUT_OF_MEMORY;
    }
    created->length = text.size;
    *run = reinterpret_cast<nopeui_text_run>(created);
    ++g_shapes;
    return NOPEUI_OK;
}

void ReleaseText(void* /*backend*/, nopeui_text_run run) {
    delete reinterpret_cast<nopeui_text_run_s*>(run);
}

nopeui_result DrawText(void* /*backend*/, nopeui_text_run /*run*/,
                       void* target, double x, double y, uint32_t color) {
    ++g_draws;
    g_draw_saw_target = target != nullptr;
    auto* d2d = static_cast<ID2D1RenderTarget*>(target);
    if (d2d == nullptr) {
        return NOPEUI_ERROR_INVALID_ARGUMENT;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    const D2D1_COLOR_F fill = D2D1::ColorF(color & 0x00FFFFFFu, 1.0f);
    if (FAILED(d2d->CreateSolidColorBrush(fill, &brush))) {
        return NOPEUI_ERROR_INTERNAL;
    }
    const float left = static_cast<float>(x);
    const float top = static_cast<float>(y);
    d2d->FillRectangle(D2D1::RectF(left, top, left + 4.0f, top + 4.0f), brush);
    brush->Release();
    return NOPEUI_OK;
}

const nopeui_platform_text kText{
    sizeof(nopeui_platform_text), MeasureText, ShapeText, ReleaseText, nullptr,
    DrawText};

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
    sizeof(nopeui_platform_surface), Create, Destroy, Resize, Present, ReadPixels,
    nullptr, nullptr, nullptr};

const nopeui_platform_loop kLoop{
    sizeof(nopeui_platform_loop), RunLoop, Wake, RequestFrame, RefreshRate};

const nopeui_platform kPlatform{
    sizeof(nopeui_platform), NOPEUI_PLATFORM_VERSION,
    NOPEUI_CAP_SURFACE | NOPEUI_CAP_HEADLESS_SURFACE, "fake", nullptr, &kSurface,
    nullptr, &kText, nullptr, nullptr, nullptr, &kLoop};

}  // namespace

const nopeui_platform* FakePlatform() noexcept {
    return &kPlatform;
}

int FakePresentCount() noexcept {
    return g_presents;
}

int FakeTextShapeCount() noexcept {
    return g_shapes;
}

int FakeTextDrawCount() noexcept {
    return g_draws;
}

bool FakeTextDrawSawTarget() noexcept {
    return g_draw_saw_target;
}

void FakeReset() noexcept {
    g_presents = 0;
    g_shapes = 0;
    g_draws = 0;
    g_draw_saw_target = false;
}

}  // namespace nopeui::test
