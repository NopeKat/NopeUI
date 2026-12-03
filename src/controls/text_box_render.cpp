#include "nopeui/controls/text_box.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>

#include "nopeui/graphics/text.h"
#include "nopeui/theme/theme.h"

#include "text_box_internal.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;
using namespace detail;

Size TextBox::MeasureOverride(Size available) noexcept {
    float text_height = style_.size + 4.0f;
    if (run_ != nullptr) {
        text_height = run_->Measure().height;
    }
    // The field floor follows the type, so a 20 DIP value still gets room for
    // its ascenders instead of sitting in a 32 DIP box.
    const float minimum = (std::max)(kMinHeight, style_.size + 16.0f);
    return Size{
        available.width,
        std::min((std::max)(text_height + kPaddingY * 2.0f, minimum), available.height)};
}

void TextBox::EnsureCaretVisible() noexcept {
    const graphics::TextRun* display = composition_run_ != nullptr
        ? composition_run_.get()
        : run_.get();
    if (display == nullptr) {
        scroll_x_ = 0.0f;
        return;
    }
    const std::size_t index = composing_ ? caret_ + composition_.size() : caret_;
    const float caret_x = display->CaretX(index);
    const float viewport = std::max(1.0f, bounds_.width - kPaddingX * 2.0f);
    if (caret_x - scroll_x_ < 0.0f) {
        scroll_x_ = caret_x;
    } else if (caret_x - scroll_x_ > viewport) {
        scroll_x_ = caret_x - viewport + 2.0f;
    }
    scroll_x_ = std::max(0.0f, scroll_x_);
}

void TextBox::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();

    std::uint32_t background = colors.surface;
    if (!IsEnabled()) {
        background = colors.button_disabled;
    } else if (hovered_) {
        background = colors.button_hover;
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(
            D2D1::ColorF(background), brush.GetAddressOf()))) {
        return;
    }
    target->FillRoundedRectangle(
        D2D1::RoundedRect(
            D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
            kCornerRadius,
            kCornerRadius),
        brush.Get());

    const bool focused = IsFocused() && IsEnabled();
    const std::uint32_t border = !IsEnabled()
        ? colors.button_disabled_border
        : (focused ? colors.accent : colors.surface_border);
    ComPtr<ID2D1SolidColorBrush> outline;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(border), outline.GetAddressOf()))) {
        const float inset = focused ? 1.0f : 0.5f;
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    bounds_.x + inset,
                    bounds_.y + inset,
                    bounds_.Right() - inset,
                    bounds_.Bottom() - inset),
                kCornerRadius,
                kCornerRadius),
            outline.Get(),
            focused ? 2.0f : 1.0f);
    }

    EnsureCaretVisible();

    PushContentClip(target);

    const float text_x = bounds_.x + kPaddingX - scroll_x_;
    const graphics::TextRun* display = composition_run_ != nullptr
        ? composition_run_.get()
        : run_.get();
    float text_y = bounds_.y + kPaddingY;

    if (display != nullptr) {
        const Size text = display->Measure();
        text_y = bounds_.y + (bounds_.height - text.height) / 2.0f;

        if (!composing_ && run_ != nullptr && HasSelection()) {
            ComPtr<ID2D1SolidColorBrush> selection_brush;
            if (SUCCEEDED(target->CreateSolidColorBrush(
                    D2D1::ColorF(colors.accent, 0.28f),
                    selection_brush.GetAddressOf()))) {
                const std::size_t start = SelectionStart();
                const std::size_t end = SelectionEnd();
                for (std::size_t index = start; index < end; ++index) {
                    const float left = run_->CaretX(index);
                    const float right = run_->CaretX(index + 1);
                    if (right <= left) {
                        continue;
                    }
                    target->FillRectangle(
                        D2D1::RectF(
                            text_x + left,
                            text_y,
                            text_x + right,
                            text_y + text.height),
                        selection_brush.Get());
                }
            }
        }

        display->Draw(target, Point{text_x, text_y}, ForegroundOr(colors.text));

        if (composing_ && !composition_.empty()) {
            const float left = display->CaretX(caret_);
            const float right = display->CaretX(caret_ + composition_.size());
            ComPtr<ID2D1SolidColorBrush> underline;
            if (SUCCEEDED(target->CreateSolidColorBrush(
                    D2D1::ColorF(colors.accent), underline.GetAddressOf()))) {
                const float y = text_y + text.height - 1.0f;
                target->DrawLine(
                    D2D1::Point2F(text_x + left, y),
                    D2D1::Point2F(text_x + right, y),
                    underline.Get(),
                    1.5f);
            }
        }
    } else if (placeholder_run_ != nullptr) {
        const Size text = placeholder_run_->Measure();
        text_y = bounds_.y + (bounds_.height - text.height) / 2.0f;
        placeholder_run_->Draw(
            target,
            Point{text_x, text_y},
            colors.text_disabled);
    }

    if (focused && caret_visible_) {
        const std::size_t index = composing_ ? caret_ + composition_.size() : caret_;
        const float caret_x = display != nullptr
            ? text_x + display->CaretX(index)
            : bounds_.x + kPaddingX;
        const float caret_top = bounds_.y + kPaddingY;
        const float caret_bottom = bounds_.Bottom() - kPaddingY;
        ComPtr<ID2D1SolidColorBrush> caret_brush;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent), caret_brush.GetAddressOf()))) {
            target->DrawLine(
                D2D1::Point2F(caret_x, caret_top),
                D2D1::Point2F(caret_x, caret_bottom),
                caret_brush.Get(),
                1.5f);
        }
    }

    PopContentClip(target);
}

Point TextBox::ImeCaretPoint() const noexcept {
    const graphics::TextRun* display = composition_run_ != nullptr
        ? composition_run_.get()
        : run_.get();
    float caret_x = bounds_.x + kPaddingX - scroll_x_;
    if (display != nullptr) {
        const std::size_t index = composing_ ? caret_ + composition_.size() : caret_;
        caret_x += display->CaretX(index);
    }
    return Point{caret_x, bounds_.Bottom() - kPaddingY};
}
}  // namespace nopeui
