// The one call the C sample cannot make itself: Direct2D is a C++ interface.
// A real stack written in C would hand the target to a helper like this one.
#include <cstdint>

#include <Windows.h>
#include <d2d1.h>

extern "C" int nopeui_example_paint_underline(void* target, float x, float y,
                                              float width, uint32_t color) {
    auto* d2d = static_cast<ID2D1RenderTarget*>(target);
    if (d2d == nullptr) {
        return 0;
    }
    const D2D1_COLOR_F fill = {
        static_cast<float>((color >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((color >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(color & 0xFFu) / 255.0f, 1.0f};
    ID2D1SolidColorBrush* brush = nullptr;
    if (FAILED(d2d->CreateSolidColorBrush(fill, &brush))) {
        return 0;
    }
    const D2D1_RECT_F line = D2D1::RectF(x, y, x + width, y + 1.0f);
    d2d->FillRectangle(line, brush);
    brush->Release();
    return 1;
}
