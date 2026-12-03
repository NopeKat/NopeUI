#include "nopeui/controls/list_box_item.h"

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

#include "nopeui/controls/control_state.h"
#include "nopeui/controls/list_box.h"
#include "nopeui/graphics/text.h"
#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {
constexpr float kPaddingX = 16.0f;
constexpr float kRowHeight = 40.0f;
// The plate spans the pane: NavigationView fills its item edge to edge and
// hangs the accent bar on the leading edge, so no inset is applied here.
constexpr float kSelectionInset = 0.0f;
// Selected rows carry the 3 by 16 DIP accent bar that NavigationView draws
// against the leading edge of the plate.
constexpr float kIndicatorWidth = 3.0f;
constexpr float kIndicatorHeight = 16.0f;
// Leading glyph column, measured the way NavigationViewItem reserves its icon:
// a 16 DIP square followed by a 12 DIP gap before the label.
constexpr float kIconSize = 16.0f;
constexpr float kIconGap = 12.0f;
constexpr wchar_t kIconFamily[] = L"Segoe Fluent Icons";

const PropertyMetadata kListBoxItemProperties[] = {
    {L"CornerRadius", PropertyValueType::Float, PropertyFlags::AffectsRender,
     PropertyValue(corner::kControl)},
    {L"FontSize", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(14.0f)},
    {L"FontBold", PropertyValueType::Bool, PropertyFlags::AffectsMeasure,
     PropertyValue(false)},
};
}  // namespace

Ref<ListBoxItem> ListBoxItem::Create(std::wstring text) noexcept {
    Ref<ListBoxItem> item(new ListBoxItem());
    item->SetText(std::move(text));
    return item;
}

void ListBoxItem::SetText(std::wstring text) noexcept {
    text_ = std::move(text);
    run_.reset();
    if (!text_.empty()) {
        auto created = graphics::TextRun::Create(text_, text_style_);
        if (created.ok()) {
            run_ = std::move(created.value());
        }
    }
    InvalidateLayout();
}

void ListBoxItem::SetTextStyle(graphics::TextStyle style) noexcept {
    if (text_style_ == style) {
        return;
    }
    text_style_ = std::move(style);
    // Rebuild the run so the row paints at the new size at once, without
    // waiting for the next bind.
    std::wstring text = text_;
    SetText(std::move(text));
}

float ListBoxItem::IconSize() noexcept {
    return kIconSize;
}

float ListBoxItem::IconGap() noexcept {
    return kIconGap;
}

void ListBoxItem::SetIcon(std::wstring glyph) noexcept {
    if (icon_ == glyph) {
        return;
    }
    icon_ = std::move(glyph);
    icon_run_.reset();
    if (!icon_.empty()) {
        graphics::TextStyle style;
        style.size = kIconSize;
        style.font_family = kIconFamily;
        auto created = graphics::TextRun::Create(icon_, style);
        if (created.ok()) {
            icon_run_ = std::move(created.value());
        }
    }
    InvalidateLayout();
}

void ListBoxItem::SetOwner(ListBox* owner, std::size_t index) noexcept {    owner_ = owner;
    index_ = index;
}

void ListBoxItem::SetSelected(bool selected) noexcept {
    if (selected_ == selected) {
        return;
    }
    selected_ = selected;
    Invalidate();
}

Size ListBoxItem::MeasureOverride(Size available) noexcept {
    return Size{available.width, std::min(kRowHeight, available.height)};
}

void ListBoxItem::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const ControlState state = ResolveControlState(IsEnabled(), hovered_, pressed_);
    const D2D1_RECT_F plate = D2D1::RectF(
        bounds_.x + kSelectionInset,
        bounds_.y,
        bounds_.Right() - kSelectionInset,
        bounds_.Bottom());

    std::uint32_t background = 0;
    float alpha = 1.0f;
    if (selected_) {
        // Subtle selected fill: a low-alpha wash of the text color, matching the
        // neutral NavigationViewItem selection instead of tinting it with accent.
        background = colors.text;
        alpha = state == ControlState::Pressed
            ? 0.04f
            : (state == ControlState::Hovered ? 0.09f : 0.06f);
    } else if (state == ControlState::Pressed) {
        background = colors.button_pressed;
    } else if (state == ControlState::Hovered) {
        background = colors.button_hover;
    }
    if (background != 0 && plate.right > plate.left) {
        ComPtr<ID2D1SolidColorBrush> brush;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(background, alpha),
                brush.GetAddressOf()))) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(plate, corner_radius_, corner_radius_),
                brush.Get());
        }
    }

    if (selected_ && IsEnabled()) {
        const float height = std::min(kIndicatorHeight, bounds_.height);
        const float top = bounds_.y + (bounds_.height - height) / 2.0f;
        ComPtr<ID2D1SolidColorBrush> indicator;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent),
                indicator.GetAddressOf()))) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        plate.left,
                        top,
                        plate.left + kIndicatorWidth,
                        top + height),
                    kIndicatorWidth / 2.0f,
                    kIndicatorWidth / 2.0f),
                indicator.Get());
        }
    }

    if (run_ != nullptr) {
        const Size text = run_->Measure();
        const std::uint32_t color = IsEnabled()
            ? ForegroundOr(colors.text)
            : colors.text_disabled;
        const float left = plate.left + kPaddingX;
        if (icon_run_ != nullptr) {
            const Size icon = icon_run_->Measure();
            icon_run_->Draw(
                target,
                Point{left, bounds_.y + (bounds_.height - icon.height) / 2.0f},
                color);
        }
        run_->Draw(
            target,
            Point{
                left + (icon_run_ != nullptr ? kIconSize + kIconGap : 0.0f),
                bounds_.y + (bounds_.height - text.height) / 2.0f},
            color);
    }

    if (IsFocused() && IsEnabled() && !pointer_focus_) {
        ComPtr<ID2D1SolidColorBrush> focus;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent), focus.GetAddressOf()))) {
            const float radius = std::max(0.0f, corner_radius_ - 1.0f);
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        plate.left + 1.0f,
                        plate.top + 1.0f,
                        plate.right - 1.0f,
                        plate.bottom - 1.0f),
                    radius,
                    radius),
                focus.Get(),
                1.0f);
        }
    }
}

void ListBoxItem::OnPointerEnter() noexcept {
    hovered_ = true;
    Invalidate();
}

void ListBoxItem::OnPointerLeave() noexcept {
    hovered_ = false;
    pressed_ = false;
    Invalidate();
}

void ListBoxItem::OnPointerDown(Point point) noexcept {
    if (Contains(point)) {
        pressed_ = true;
        pointer_focus_ = true;
        Invalidate();
    }
}

void ListBoxItem::OnPointerUp(Point point) noexcept {
    const bool activate = pressed_ && Contains(point);
    pressed_ = false;
    Invalidate();
    if (activate && owner_ != nullptr) {
        owner_->SetSelectedIndex(index_);
    }
}

bool ListBoxItem::IsFocusable() const noexcept {
    return IsEnabled();
}

void ListBoxItem::CollectFocusable(std::vector<Element*>&) noexcept {
    // Rows take focus from a click or the list's arrow keys, but the list is
    // the single Tab stop instead of every realized row.
}

bool ListBoxItem::OnKeyDown(unsigned int key) noexcept {
    pointer_focus_ = false;
    return owner_ != nullptr && owner_->OnItemKeyDown(index_, key);
}

bool ListBoxItem::OnKeyUp(unsigned int key) noexcept {
    return owner_ != nullptr && owner_->OnItemKeyUp(index_, key);
}

AccessibleRole ListBoxItem::AccessibilityRole() const noexcept {
    return AccessibleRole::ListItem;
}

std::wstring ListBoxItem::AccessibilityName() const {
    return text_;
}

bool ListBoxItem::HasAccessibilitySelectionItem() const noexcept {
    return true;
}

bool ListBoxItem::AccessibilityIsSelected() const noexcept {
    return selected_;
}

void ListBoxItem::SelectAccessibility() noexcept {
    if (owner_ != nullptr) {
        owner_->SetSelectedIndex(index_);
    }
}

void ListBoxItem::AddToAccessibilitySelection() noexcept {
    SelectAccessibility();
}

void ListBoxItem::RemoveFromAccessibilitySelection() noexcept {
    if (owner_ != nullptr && selected_) {
        owner_->ClearSelection();
    }
}

Element* ListBoxItem::AccessibilitySelectionContainer() noexcept {
    return owner_;
}

const PropertyMetadata* ListBoxItem::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kListBoxItemProperties);
    }
    return kListBoxItemProperties;
}

bool ListBoxItem::GetControlProperty(
    std::wstring_view name,
    PropertyValue* value) const noexcept {
    if (name == L"CornerRadius") {
        *value = PropertyValue(corner_radius_);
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

bool ListBoxItem::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    if (name == L"CornerRadius") {
        float radius = 0.0f;
        if (!value.AsFloat(&radius)) {
            return false;
        }
        corner_radius_ = std::max(0.0f, radius);
        Invalidate();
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

}  // namespace nopeui
