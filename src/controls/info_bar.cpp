#include "nopeui/controls/info_bar.h"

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
#include <utility>

#include "nopeui/graphics/text.h"
#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kHeight = 48.0f;
constexpr float kPaddingX = 16.0f;
constexpr float kIconSize = 6.0f;
constexpr float kIconGap = 12.0f;
constexpr float kMessageGap = 10.0f;
constexpr float kCloseSize = 32.0f;

graphics::TextStyle TitleStyle() noexcept {
    graphics::TextStyle style;
    style.size = 13.0f;
    style.bold = true;
    return style;
}

graphics::TextStyle MessageStyle() noexcept {
    graphics::TextStyle style;
    style.size = 13.0f;
    return style;
}

std::uint32_t SeverityColor(InfoBarSeverity severity) noexcept {
    switch (severity) {
        case InfoBarSeverity::Success:
            return 0x107C10;
        case InfoBarSeverity::Warning:
            return 0x9D5D00;
        case InfoBarSeverity::Error:
            return 0xC42B1C;
        case InfoBarSeverity::Informational:
            break;
    }
    return 0x0067C0;
}

}  // namespace

Ref<InfoBar> InfoBar::Create() noexcept {
    return Ref<InfoBar>(new InfoBar());
}

void InfoBar::SetSeverity(InfoBarSeverity severity) noexcept {
    severity_ = severity;
    Invalidate();
}

void InfoBar::SetTitle(std::wstring text) noexcept {
    title_ = std::move(text);
    RebuildRuns();
    InvalidateLayout();
}

void InfoBar::SetMessage(std::wstring text) noexcept {
    message_ = std::move(text);
    RebuildRuns();
    InvalidateLayout();
}

void InfoBar::RebuildRuns() noexcept {
    texts_.title.reset();
    texts_.message.reset();
    if (!title_.empty()) {
        auto run = graphics::TextRun::Create(title_, TitleStyle());
        if (run.ok()) {
            texts_.title = std::move(run.value());
        }
    }
    if (!message_.empty()) {
        auto run = graphics::TextRun::Create(message_, MessageStyle());
        if (run.ok()) {
            texts_.message = std::move(run.value());
        }
    }
}

void InfoBar::SetIsOpen(bool open) noexcept {
    if (open_ == open) {
        return;
    }
    open_ = open;
    InvalidateLayout();
}

void InfoBar::SetIsClosable(bool closable) noexcept {
    closable_ = closable;
    InvalidateLayout();
}

Size InfoBar::MeasureOverride(Size available) noexcept {
    if (!open_) {
        return Size{0.0f, 0.0f};
    }
    float width = kPaddingX * 2.0f + kIconSize + kIconGap;
    if (texts_.title != nullptr) {
        width += texts_.title->Measure().width;
    }
    if (texts_.title != nullptr && texts_.message != nullptr) {
        width += kMessageGap;
    }
    if (texts_.message != nullptr) {
        width += texts_.message->Measure().width;
    }
    if (closable_) {
        width += kCloseSize;
    }
    return Size{
        std::min(width, available.width),
        std::min(kHeight, available.height)};
}

Rect InfoBar::CloseRect() const noexcept {
    return Rect{
        bounds_.Right() - kCloseSize - 6.0f,
        bounds_.y + (bounds_.height - kCloseSize) / 2.0f,
        kCloseSize,
        kCloseSize};
}

bool InfoBar::CloseHit(Point point) const noexcept {
    if (!closable_) {
        return false;
    }
    const Rect rect = CloseRect();
    return point.x >= rect.x && point.x < rect.Right() && point.y >= rect.y &&
           point.y < rect.Bottom();
}

void InfoBar::PaintContent(ID2D1RenderTarget* target) noexcept {
    if (!open_) {
        return;
    }
    const Theme& colors = Colors();
    const std::uint32_t severity_color = SeverityColor(severity_);
    const D2D1_RECT_F rect =
        D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom());

    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(
            D2D1::ColorF(severity_color, 0.10f), brush.GetAddressOf()))) {
        return;
    }
    target->FillRoundedRectangle(
        D2D1::RoundedRect(rect, corner::kControl, corner::kControl),
        brush.Get());

    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(severity_color, 0.35f), brush.GetAddressOf()))) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    rect.left + 0.5f,
                    rect.top + 0.5f,
                    rect.right - 0.5f,
                    rect.bottom - 0.5f),
                corner::kControl,
                corner::kControl),
            brush.Get(),
            1.0f);
    }

    const float middle = bounds_.y + bounds_.height / 2.0f;
    float x = bounds_.x + kPaddingX;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(severity_color), brush.GetAddressOf()))) {
        target->FillEllipse(
            D2D1::Ellipse(
                D2D1::Point2F(x + kIconSize / 2.0f, middle),
                kIconSize / 2.0f,
                kIconSize / 2.0f),
            brush.Get());
    }
    x += kIconSize + kIconGap;

    if (texts_.title != nullptr) {
        const Size measured = texts_.title->Measure();
        texts_.title->Draw(target, Point{x, middle - measured.height / 2.0f}, colors.text);
        x += measured.width + kMessageGap;
    }
    if (texts_.message != nullptr) {
        const Size measured = texts_.message->Measure();
        texts_.message->Draw(
            target,
            Point{x, middle - measured.height / 2.0f},
            colors.text_secondary);
    }

    if (closable_) {
        const Rect close = CloseRect();
        if (close_hovered_ &&
            SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.button_hover), brush.GetAddressOf()))) {
            target->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(close.x + close.width / 2.0f, close.y + close.height / 2.0f),
                    close.width / 2.0f,
                    close.height / 2.0f),
                brush.Get());
        }
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.text_secondary), brush.GetAddressOf()))) {
            const float center_x = close.x + close.width / 2.0f;
            const float center_y = close.y + close.height / 2.0f;
            const float arm = 4.5f;
            target->DrawLine(
                D2D1::Point2F(center_x - arm, center_y - arm),
                D2D1::Point2F(center_x + arm, center_y + arm),
                brush.Get(),
                1.3f);
            target->DrawLine(
                D2D1::Point2F(center_x + arm, center_y - arm),
                D2D1::Point2F(center_x - arm, center_y + arm),
                brush.Get(),
                1.3f);
        }
    }
}

void InfoBar::OnPointerEnter() noexcept {
    hovered_ = true;
}

void InfoBar::OnPointerLeave() noexcept {
    hovered_ = false;
    close_hovered_ = false;
    pressed_ = false;
    Invalidate();
}

void InfoBar::OnPointerMove(Point point) noexcept {
    const bool hovered = CloseHit(point);
    if (hovered != close_hovered_) {
        close_hovered_ = hovered;
        Invalidate();
    }
}

void InfoBar::OnPointerDown(Point point) noexcept {
    pressed_ = CloseHit(point);
    Invalidate();
}

void InfoBar::OnPointerUp(Point point) noexcept {
    const bool activate = pressed_ && CloseHit(point);
    pressed_ = false;
    Invalidate();
    if (!activate) {
        return;
    }
    SetIsOpen(false);
    if (close_handler_) {
        auto handler = close_handler_;
        handler();
    }
}

AccessibleRole InfoBar::AccessibilityRole() const noexcept {
    return AccessibleRole::Group;
}

std::wstring InfoBar::AccessibilityName() const {
    return title_.empty() ? message_ : title_;
}

}  // namespace nopeui
