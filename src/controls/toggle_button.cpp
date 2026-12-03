#include "nopeui/controls/toggle_button.h"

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
#include <iterator>
#include <utility>

#include "nopeui/controls/control_state.h"
#include "nopeui/graphics/text.h"
#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

const PropertyMetadata kToggleButtonProperties[] = {
    {L"Text", PropertyValueType::String, PropertyFlags::None, PropertyValue(std::wstring())},
    {L"IsChecked", PropertyValueType::Bool, PropertyFlags::AffectsRender, PropertyValue(false)},
    {L"FontSize", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(14.0f)},
    {L"FontBold", PropertyValueType::Bool, PropertyFlags::AffectsMeasure,
     PropertyValue(false)},
};

constexpr float kPaddingX = 16.0f;
constexpr float kPaddingY = 8.0f;
constexpr float kMinWidth = 88.0f;
constexpr float kMinHeight = 32.0f;
constexpr float kCornerRadius = corner::kControl;

}  // namespace

Ref<ToggleButton> ToggleButton::Create(std::wstring text) noexcept {
    Ref<ToggleButton> button(new ToggleButton());
    button->text_ = std::move(text);
    auto run = graphics::TextRun::Create(button->text_, button->text_style_);
    if (run.ok()) {
        button->run_ = std::move(run.value());
    }
    return button;
}

void ToggleButton::SetTextStyle(graphics::TextStyle style) noexcept {
    if (text_style_ == style) {
        return;
    }
    text_style_ = std::move(style);
    run_.reset();
    auto created = graphics::TextRun::Create(text_, text_style_);
    if (created.ok()) {
        run_ = std::move(created.value());
    }
    InvalidateLayout();
}

void ToggleButton::SetText(std::wstring text) noexcept {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    run_.reset();
    auto created = graphics::TextRun::Create(text_, text_style_);
    if (created.ok()) {
        run_ = std::move(created.value());
    }
    InvalidateLayout();
}

void ToggleButton::SetChecked(bool checked) noexcept {
    if (checked_ == checked) {
        return;
    }
    const bool previous = checked_;
    checked_ = checked;
    Invalidate();
    RaiseControlPropertyChange(
        L"IsChecked", PropertyValue(previous), PropertyValue(checked_));
    if (checked_changed_) {
        checked_changed_(checked_);
    }
}

Size ToggleButton::MeasureOverride(Size available) noexcept {
    const Size text = run_ != nullptr
        ? run_->Measure()
        : Size{static_cast<float>(text_.size()) * 8.0f, 20.0f};
    return Size{
        std::min(std::max(text.width + kPaddingX * 2.0f, kMinWidth), available.width),
        std::min(std::max(text.height + kPaddingY * 2.0f, kMinHeight), available.height)};
}

void ToggleButton::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const ControlState state = ResolveControlState(IsEnabled(), hovered_, pressed_);
    std::uint32_t background = colors.button;
    if (checked_) {
        background = state == ControlState::Disabled ? colors.button_disabled : colors.accent;
    } else {
        switch (state) {
            case ControlState::Disabled:
                background = colors.button_disabled;
                break;
            case ControlState::Pressed:
                background = colors.button_pressed;
                break;
            case ControlState::Hovered:
                background = colors.button_hover;
                break;
            case ControlState::Normal:
                break;
        }
    }
    const std::uint32_t border = state == ControlState::Disabled
        ? colors.button_disabled_border
        : (checked_ ? background : colors.button_border);
    const std::uint32_t text_color = state == ControlState::Disabled
        ? colors.text_disabled
        : (checked_ ? colors.background : ForegroundOr(colors.text));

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

    ComPtr<ID2D1SolidColorBrush> outline;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(border), outline.GetAddressOf()))) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    bounds_.x + 0.5f,
                    bounds_.y + 0.5f,
                    bounds_.Right() - 0.5f,
                    bounds_.Bottom() - 0.5f),
                kCornerRadius,
                kCornerRadius),
            outline.Get(),
            1.0f);
    }

    if (run_ != nullptr) {
        const Size text = run_->Measure();
        run_->Draw(
            target,
            Point{
                bounds_.x + (bounds_.width - text.width) / 2.0f,
                bounds_.y + (bounds_.height - text.height) / 2.0f},
            text_color);
    }

    if (IsFocused() && IsEnabled()) {
        ComPtr<ID2D1SolidColorBrush> focus;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(checked_ ? colors.text : colors.accent), focus.GetAddressOf()))) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        bounds_.x + 2.5f,
                        bounds_.y + 2.5f,
                        bounds_.Right() - 2.5f,
                        bounds_.Bottom() - 2.5f),
                    kCornerRadius,
                    kCornerRadius),
                focus.Get(),
                1.0f);
        }
    }
}

void ToggleButton::OnPointerEnter() noexcept {
    hovered_ = true;
    Invalidate();
}

void ToggleButton::OnPointerLeave() noexcept {
    hovered_ = false;
    pressed_ = false;
    Invalidate();
}

void ToggleButton::OnPointerDown(Point point) noexcept {
    if (Contains(point)) {
        pressed_ = true;
        hovered_ = true;
        Invalidate();
    }
}

void ToggleButton::OnPointerUp(Point point) noexcept {
    const bool activate = pressed_ && Contains(point);
    pressed_ = false;
    Invalidate();
    if (activate) {
        Activate();
    }
}

bool ToggleButton::IsFocusable() const noexcept {
    return IsEnabled();
}

bool ToggleButton::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled() || (key != VK_SPACE && key != VK_RETURN)) {
        return false;
    }
    if (!pressed_) {
        pressed_ = true;
        Invalidate();
    }
    return true;
}

bool ToggleButton::OnKeyUp(unsigned int key) noexcept {
    if (!IsEnabled() || (key != VK_SPACE && key != VK_RETURN)) {
        return false;
    }
    const bool activate = pressed_;
    pressed_ = false;
    Invalidate();
    if (activate) {
        Activate();
    }
    return true;
}

void ToggleButton::Toggle() noexcept {
    SetChecked(!checked_);
}

void ToggleButton::Activate() noexcept {
    Toggle();
    click_.Raise();
}

const PropertyMetadata* ToggleButton::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kToggleButtonProperties);
    }
    return kToggleButtonProperties;
}

bool ToggleButton::GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept {
    if (name == L"Text") {
        *value = PropertyValue(text_);
        return true;
    }
    if (name == L"IsChecked") {
        *value = PropertyValue(checked_);
        return true;
    }
    if (name == L"FontSize") {
        *value = PropertyValue(text_style_.size);
        return true;
    }
    if (name == L"FontBold") {
        *value = PropertyValue(text_style_.bold);
        return true;
    }
    return false;
}

bool ToggleButton::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    if (name == L"Text") {
        std::wstring text;
        if (!value.AsString(&text)) {
            return false;
        }
        SetText(std::move(text));
        return true;
    }
    if (name == L"IsChecked") {
        bool checked = false;
        if (!value.AsBool(&checked)) {
            return false;
        }
        SetChecked(checked);
        return true;
    }
    if (name == L"FontSize") {
        float size = 0.0f;
        if (!value.AsFloat(&size) || size <= 0.0f) {
            return false;
        }
        graphics::TextStyle style = text_style_;
        style.size = size;
        SetTextStyle(std::move(style));
        return true;
    }
    if (name == L"FontBold") {
        bool bold = false;
        if (!value.AsBool(&bold)) {
            return false;
        }
        graphics::TextStyle style = text_style_;
        style.bold = bold;
        SetTextStyle(std::move(style));
        return true;
    }
    return false;
}

AccessibleRole ToggleButton::AccessibilityRole() const noexcept {
    return AccessibleRole::Button;
}

std::wstring ToggleButton::AccessibilityName() const {
    return text_;
}

bool ToggleButton::HasAccessibilityInvoke() const noexcept {
    return true;
}

bool ToggleButton::HasAccessibilityToggle() const noexcept {
    return true;
}

bool ToggleButton::AccessibilityToggleOn() const noexcept {
    return checked_;
}

void ToggleButton::InvokeAccessibility() noexcept {
    if (IsEnabled()) {
        Activate();
    }
}

void ToggleButton::ToggleAccessibility() noexcept {
    if (IsEnabled()) {
        Activate();
    }
}

}  // namespace nopeui
