#include "nopeui/controls/combo_box.h"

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

#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/control_state.h"
#include "nopeui/graphics/text.h"
#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kMinWidth = 160.0f;
constexpr float kHeight = 32.0f;
constexpr float kPaddingX = 10.0f;
constexpr float kChevronWidth = 24.0f;
constexpr float kTextSize = 13.0f;

const PropertyMetadata kComboBoxProperties[] = {
    {L"FontSize", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(13.0f)},
    {L"FontBold", PropertyValueType::Bool, PropertyFlags::AffectsMeasure,
     PropertyValue(false)},
};

}  // namespace

Ref<ComboBox> ComboBox::Create() noexcept {
    Ref<ComboBox> box(new ComboBox());
    box->text_style_.size = kTextSize;
    return box;
}

void ComboBox::SetTextStyle(graphics::TextStyle style) noexcept {
    if (text_style_ == style) {
        return;
    }
    text_style_ = std::move(style);
    placeholder_run_.reset();
    auto run = graphics::TextRun::Create(placeholder_, text_style_);
    if (run.ok()) {
        placeholder_run_ = std::move(run.value());
    }
    RebuildRuns();
    InvalidateLayout();
}

void ComboBox::SetPlaceholder(std::wstring text) noexcept {
    placeholder_ = std::move(text);
    placeholder_run_.reset();
    auto run = graphics::TextRun::Create(placeholder_, text_style_);
    if (run.ok()) {
        placeholder_run_ = std::move(run.value());
    }
    InvalidateLayout();
}

void ComboBox::SetItems(std::vector<std::wstring> items) noexcept {
    items_ = std::move(items);
    if (selected_ >= items_.size()) {
        selected_ = kNoSelection;
    }
    RebuildRuns();
    InvalidateLayout();
}

void ComboBox::RebuildRuns() noexcept {
    runs_.clear();
    runs_.reserve(items_.size());
    for (const std::wstring& item : items_) {
        auto run = graphics::TextRun::Create(item, text_style_);
        runs_.push_back(run.ok() ? std::move(run.value()) : nullptr);
    }
}

const std::wstring& ComboBox::ItemText(std::size_t index) const noexcept {
    static const std::wstring kEmpty;
    return index < items_.size() ? items_[index] : kEmpty;
}

const std::wstring& ComboBox::SelectedText() const noexcept {
    return selected_ < items_.size() ? items_[selected_] : placeholder_;
}

void ComboBox::SetSelectedIndex(std::size_t index) noexcept {
    if (index >= items_.size()) {
        index = kNoSelection;
    }
    if (index == selected_) {
        return;
    }
    selected_ = index;
    Invalidate();
    if (selection_changed_) {
        selection_changed_(selected_);
    }
}

float ComboBox::TextWidth() const noexcept {
    float width = 0.0f;
    if (placeholder_run_ != nullptr) {
        width = placeholder_run_->Measure().width;
    }
    for (const auto& run : runs_) {
        if (run != nullptr) {
            width = std::max(width, run->Measure().width);
        }
    }
    return width;
}

Size ComboBox::MeasureOverride(Size available) noexcept {
    const float width = std::max(kMinWidth, TextWidth() + kPaddingX * 2.0f + kChevronWidth);
    return Size{
        std::min(width, available.width),
        std::min(kHeight, available.height)};
}

void ComboBox::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const ControlState state = ResolveControlState(IsEnabled(), hovered_ || open_, pressed_);
    std::uint32_t fill = colors.background;
    switch (state) {
        case ControlState::Disabled:
            fill = colors.button_disabled;
            break;
        case ControlState::Pressed:
        case ControlState::Normal:
        case ControlState::Hovered:
            fill = colors.background;
            break;
    }
    const std::uint32_t border = state == ControlState::Disabled
        ? colors.button_disabled_border
        : (open_ || IsFocused() ? colors.accent : colors.button_border);

    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(
            D2D1::ColorF(fill), brush.GetAddressOf()))) {
        return;
    }
    const D2D1_RECT_F rect =
        D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom());
    target->FillRoundedRectangle(
        D2D1::RoundedRect(rect, corner::kControl, corner::kControl),
        brush.Get());

    if (state == ControlState::Hovered && state != ControlState::Disabled) {
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.button_hover, 0.35f), brush.GetAddressOf()))) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(rect, corner::kControl, corner::kControl),
                brush.Get());
        }
    }

    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(border), brush.GetAddressOf()))) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    bounds_.x + 0.5f,
                    bounds_.y + 0.5f,
                    bounds_.Right() - 0.5f,
                    bounds_.Bottom() - 0.5f),
                corner::kControl,
                corner::kControl),
            brush.Get(),
            open_ || IsFocused() ? 1.5f : 1.0f);
    }

    const bool has_selection = selected_ < items_.size();
    graphics::TextRun* run = nullptr;
    std::wstring fallback;
    if (has_selection && selected_ < runs_.size()) {
        run = runs_[selected_].get();
        fallback = items_[selected_];
    } else {
        run = placeholder_run_.get();
        fallback = placeholder_;
    }
    const std::uint32_t text_color = state == ControlState::Disabled
        ? colors.text_disabled
        : (has_selection ? ForegroundOr(colors.text) : colors.text_secondary);
    if (run != nullptr) {
        const Size measured = run->Measure();
        run->Draw(
            target,
            Point{
                bounds_.x + kPaddingX,
                bounds_.y + (bounds_.height - measured.height) / 2.0f},
            text_color);
    }

    // Chevron: two lines meeting at the bottom, so it matches the menu arrows.
    const float chevron_x = bounds_.Right() - kChevronWidth / 2.0f - 4.0f;
    const float chevron_y = bounds_.y + bounds_.height / 2.0f;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(text_color), brush.GetAddressOf()))) {
        target->DrawLine(
            D2D1::Point2F(chevron_x - 4.0f, chevron_y - 2.0f),
            D2D1::Point2F(chevron_x, chevron_y + 2.5f),
            brush.Get(),
            1.4f);
        target->DrawLine(
            D2D1::Point2F(chevron_x, chevron_y + 2.5f),
            D2D1::Point2F(chevron_x + 4.0f, chevron_y - 2.0f),
            brush.Get(),
            1.4f);
    }
}

void ComboBox::OnPointerEnter() noexcept {
    hovered_ = true;
    Invalidate();
}

void ComboBox::OnPointerLeave() noexcept {
    hovered_ = false;
    pressed_ = false;
    Invalidate();
}

void ComboBox::OnPointerDown(Point point) noexcept {
    if (Contains(point)) {
        pressed_ = true;
        Invalidate();
    }
}

void ComboBox::OnPointerUp(Point point) noexcept {
    const bool activate = pressed_ && Contains(point);
    pressed_ = false;
    Invalidate();
    if (!activate || !IsEnabled()) {
        return;
    }
    if (open_) {
        CloseDropDown();
    } else {
        OpenDropDown();
    }
}

void ComboBox::OpenDropDown() noexcept {
    if (open_ || items_.empty()) {
        return;
    }

    SetPopupClosedHandler([this] {
        open_ = false;
        Invalidate();
    });

    auto menu = ContextMenu::Create();
    // The open list uses the same type as the closed control, so opening the
    // drop-down does not restyle the value.
    menu->SetTextStyle(text_style_);
    for (std::size_t index = 0; index < items_.size(); ++index) {
        menu->AddCheckedItem(items_[index], index == selected_, [this, index] {
            SetSelectedIndex(index);
        });
    }
    RequestPopup(menu, Point{bounds_.x, bounds_.Bottom()});
    open_ = true;
    Invalidate();
}

void ComboBox::CloseDropDown() noexcept {
    if (!open_) {
        return;
    }
    RequestClosePopup();
}

void ComboBox::OnPopupOpened() noexcept {
    open_ = true;
    Invalidate();
}

bool ComboBox::IsFocusable() const noexcept {
    return IsEnabled();
}

bool ComboBox::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled() || items_.empty()) {
        return false;
    }
    if (open_) {
        return false;
    }
    switch (key) {
        case VK_DOWN:
        case VK_RIGHT: {
            const std::size_t next =
                selected_ == kNoSelection ? 0 : std::min(selected_ + 1, items_.size() - 1);
            SetSelectedIndex(next);
            return true;
        }
        case VK_UP:
        case VK_LEFT: {
            if (selected_ == kNoSelection) {
                return true;
            }
            SetSelectedIndex(selected_ == 0 ? 0 : selected_ - 1);
            return true;
        }
        case VK_SPACE:
        case VK_RETURN:
        case VK_F4:
            OpenDropDown();
            return true;
        default:
            return false;
    }
}

AccessibleRole ComboBox::AccessibilityRole() const noexcept {
    return AccessibleRole::ComboBox;
}

std::wstring ComboBox::AccessibilityName() const {
    return SelectedText();
}

bool ComboBox::HasAccessibilityValue() const noexcept {
    return true;
}

std::wstring ComboBox::AccessibilityValue() const {
    return SelectedText();
}

bool ComboBox::SetAccessibilityValue(std::wstring_view value) {
    for (std::size_t index = 0; index < items_.size(); ++index) {
        if (items_[index] == value) {
            SetSelectedIndex(index);
            return true;
        }
    }
    return false;
}

const PropertyMetadata* ComboBox::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kComboBoxProperties);
    }
    return kComboBoxProperties;
}

bool ComboBox::GetControlProperty(
    std::wstring_view name,
    PropertyValue* value) const noexcept {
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

bool ComboBox::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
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

}  // namespace nopeui
