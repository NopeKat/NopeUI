#include "nopeui/controls/context_menu.h"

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

#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kItemHeight = 30.0f;
constexpr float kSeparatorHeight = 9.0f;
constexpr float kPaddingX = 10.0f;
constexpr float kPaddingY = 6.0f;
constexpr float kMinWidth = 180.0f;
constexpr float kCheckGutter = 18.0f;
constexpr float kCornerRadius = corner::kOverlay;
constexpr std::uint32_t kNoItem = 0xffffffffu;

}  // namespace

Ref<ContextMenu> ContextMenu::Create() noexcept {
    Ref<ContextMenu> menu(new ContextMenu());
    menu->text_style_.size = 13.0f;
    menu->SetClosePopupOnClick(true);
    return menu;
}

void ContextMenu::SetTextStyle(graphics::TextStyle style) noexcept {
    if (text_style_ == style) {
        return;
    }
    text_style_ = std::move(style);
    RebuildRuns();
    InvalidateLayout();
}

void ContextMenu::RebuildRuns() noexcept {
    for (Item& item : items_) {
        if (item.separator) {
            continue;
        }
        item.run.reset();
        auto run = graphics::TextRun::Create(item.text, text_style_);
        if (run.ok()) {
            item.run = std::move(run.value());
        }
    }
}

void ContextMenu::AddRow(
    std::wstring text,
    bool checked,
    std::function<void()> handler,
    bool separator) {
    Item item;
    item.text = std::move(text);
    if (!separator) {
        auto run = graphics::TextRun::Create(item.text, text_style_);
        if (run.ok()) {
            item.run = std::move(run.value());
        }
    }
    item.handler = std::move(handler);
    item.checked = checked;
    item.separator = separator;
    items_.push_back(std::move(item));
    InvalidateLayout();
}

void ContextMenu::AddItem(std::wstring text, std::function<void()> handler) noexcept {
    AddRow(std::move(text), false, std::move(handler), false);
}

void ContextMenu::AddCheckedItem(
    std::wstring text,
    bool checked,
    std::function<void()> handler) noexcept {
    AddRow(std::move(text), checked, std::move(handler), false);
}

void ContextMenu::AddToggleItem(
    std::wstring text,
    bool checked,
    std::function<void(bool)> handler) noexcept {
    AddRow(std::move(text), checked, std::function<void()>(), false);
    items_.back().toggle = std::move(handler);
}

void ContextMenu::AddSeparator() noexcept {
    AddRow(std::wstring(), false, std::function<void()>(), true);
}

bool ContextMenu::HasChecks() const noexcept {
    for (const Item& item : items_) {
        if (item.checked) {
            return true;
        }
    }
    return false;
}

float ContextMenu::RowHeight(std::size_t index) const noexcept {
    if (index >= items_.size()) {
        return 0.0f;
    }
    return items_[index].separator ? kSeparatorHeight : kItemHeight;
}

float ContextMenu::RowTop(std::size_t index) const noexcept {
    float top = kPaddingY;
    for (std::size_t offset = 0; offset < index && offset < items_.size(); ++offset) {
        top += RowHeight(offset);
    }
    return top;
}

float ContextMenu::ContentHeight() const noexcept {
    float height = kPaddingY * 2.0f;
    for (const Item& item : items_) {
        height += item.separator ? kSeparatorHeight : kItemHeight;
    }
    return height;
}

Size ContextMenu::MeasureOverride(Size available) noexcept {
    const bool checks = HasChecks();
    float width = kMinWidth;
    for (const auto& item : items_) {
        if (item.separator) {
            continue;
        }
        const float text_width = item.run != nullptr
            ? item.run->Measure().width
            : static_cast<float>(item.text.size()) * 7.0f;
        width = std::max(
            width,
            text_width + kPaddingX * 2.0f + (checks ? kCheckGutter : 0.0f));
    }
    return Size{
        std::min(width, available.width),
        std::min(ContentHeight(), available.height)};
}

void ContextMenu::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const bool checks = HasChecks();
    ComPtr<ID2D1SolidColorBrush> background;
    if (FAILED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.surface), background.GetAddressOf()))) {
        return;
    }
    target->FillRoundedRectangle(
        D2D1::RoundedRect(
            D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
            kCornerRadius,
            kCornerRadius),
        background.Get());

    ComPtr<ID2D1SolidColorBrush> outline;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.surface_border), outline.GetAddressOf()))) {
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

    ComPtr<ID2D1SolidColorBrush> hover;
    target->PushAxisAlignedClip(
        D2D1::RectF(
            bounds_.x,
            bounds_.y + kPaddingY,
            bounds_.Right(),
            bounds_.Bottom() - kPaddingY),
        D2D1_ANTIALIAS_MODE_ALIASED);
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.button_hover), hover.GetAddressOf()))) {
        for (std::uint32_t index = 0; index < items_.size(); ++index) {
            if (index != hovered_ || items_[index].separator) {
                continue;
            }
            const float top = bounds_.y + RowTop(index) - scroll_;
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        bounds_.x + 4.0f,
                        top + 1.0f,
                        bounds_.Right() - 4.0f,
                        top + kItemHeight - 1.0f),
                    3.0f,
                    3.0f),
                hover.Get());
        }
    }

    if (outline) {
        for (std::uint32_t index = 0; index < items_.size(); ++index) {
            if (!items_[index].separator) {
                continue;
            }
            const float y = bounds_.y + RowTop(index) - scroll_ + kSeparatorHeight / 2.0f;
            target->DrawLine(
                D2D1::Point2F(bounds_.x + kPaddingX, y),
                D2D1::Point2F(bounds_.Right() - kPaddingX, y),
                outline.Get(),
                1.0f);
        }
    }

    ComPtr<ID2D1SolidColorBrush> text;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.text), text.GetAddressOf()))) {
        ComPtr<ID2D1SolidColorBrush> check;
        if (checks) {
            target->CreateSolidColorBrush(D2D1::ColorF(colors.accent), check.GetAddressOf());
        }
        for (std::uint32_t index = 0; index < items_.size(); ++index) {
            const Item& item = items_[index];
            if (item.separator) {
                continue;
            }
            const float top = bounds_.y + RowTop(index) - scroll_;
            if (item.checked && check) {
                const float middle = top + kItemHeight / 2.0f;
                const float x = bounds_.x + kPaddingX + 2.0f;
                target->DrawLine(
                    D2D1::Point2F(x, middle),
                    D2D1::Point2F(x + 3.5f, middle + 4.0f),
                    check.Get(),
                    1.6f);
                target->DrawLine(
                    D2D1::Point2F(x + 3.5f, middle + 4.0f),
                    D2D1::Point2F(x + 10.0f, middle - 4.5f),
                    check.Get(),
                    1.6f);
            }
            if (item.run == nullptr) {
                continue;
            }
            const Size measured = item.run->Measure();
            item.run->Draw(
                target,
                Point{
                    bounds_.x + kPaddingX + (checks ? kCheckGutter : 0.0f),
                    top + (kItemHeight - measured.height) / 2.0f},
                colors.text);
        }
    }
    PopContentClip(target);
}

float ContextMenu::MaxScroll() const noexcept {
    return std::max(0.0f, ContentHeight() - bounds_.height);
}

void ContextMenu::EnsureVisible(int index) noexcept {
    if (index < 0 || static_cast<std::size_t>(index) >= items_.size()) {
        return;
    }
    const float top = RowTop(static_cast<std::size_t>(index)) - kPaddingY;
    const float row_height = RowHeight(static_cast<std::size_t>(index));
    const float visible = bounds_.height - kPaddingY * 2.0f;
    if (top < scroll_) {
        scroll_ = top;
    } else if (top + row_height > scroll_ + visible) {
        scroll_ = top + row_height - visible;
    }
    scroll_ = std::clamp(scroll_, 0.0f, MaxScroll());
}

void ContextMenu::Activate(int index) noexcept {
    if (index < 0 || static_cast<std::size_t>(index) >= items_.size()) {
        return;
    }
    Item& item = items_[static_cast<std::size_t>(index)];
    if (item.separator) {
        return;
    }
    auto toggle = item.toggle;
    auto handler = item.handler;
    bool next = item.checked;
    if (toggle) {
        next = !item.checked;
        item.checked = next;
    }
    // Close first so a command that opens another popup is not dismissed by
    // the pending close of this menu.
    RequestClosePopup();
    if (toggle) {
        toggle(next);
        return;
    }
    if (handler) {
        handler();
    }
}

void ContextMenu::ShowAt(Element& anchor) noexcept {
    ShowAt(anchor, Point{});
}

void ContextMenu::ShowAt(Element& anchor, Point offset) noexcept {
    const Rect bounds = anchor.Bounds();
    AddRef();
    Ref<Element> self(this);
    anchor.RequestPopup(std::move(self), Point{bounds.x + offset.x, bounds.Bottom() + offset.y});
}

bool ContextMenu::IsFocusable() const noexcept {
    return IsEnabled();
}

void ContextMenu::OnPopupOpened() noexcept {
    scroll_ = 0.0f;
    hovered_ = kNoItem;
    pressed_ = false;
    Invalidate();
}

int ContextMenu::NextSelectable(int from, int step) const noexcept {
    const int count = static_cast<int>(items_.size());
    if (count == 0) {
        return -1;
    }
    int index = from;
    for (int guard = 0; guard < count; ++guard) {
        index += step;
        if (index < 0) {
            index = count - 1;
        } else if (index >= count) {
            index = 0;
        }
        if (!items_[static_cast<std::size_t>(index)].separator) {
            return index;
        }
    }
    return -1;
}

bool ContextMenu::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    const int count = static_cast<int>(items_.size());
    if (count == 0) {
        return false;
    }
    int index = hovered_ == kNoItem ? -1 : static_cast<int>(hovered_);
    switch (key) {
        case VK_DOWN:
            index = NextSelectable(index, 1);
            break;
        case VK_UP:
            index = NextSelectable(index < 0 ? 0 : index, -1);
            break;
        case VK_HOME:
            index = NextSelectable(-1, 1);
            break;
        case VK_END:
            index = NextSelectable(count, -1);
            break;
        case VK_RETURN:
        case VK_SPACE:
            Activate(index);
            return true;
        default:
            return false;
    }
    if (index < 0) {
        return true;
    }
    hovered_ = static_cast<std::uint32_t>(index);
    EnsureVisible(index);
    Invalidate();
    return true;
}

bool ContextMenu::OnWheel(int delta) noexcept {
    const float step = kItemHeight * 3.0f;
    const float next = std::clamp(
        scroll_ - (static_cast<float>(delta) / static_cast<float>(WHEEL_DELTA)) * step,
        0.0f,
        MaxScroll());
    if (next != scroll_) {
        scroll_ = next;
        Invalidate();
    }
    return true;
}

int ContextMenu::ItemAt(Point point) const noexcept {
    if (!Contains(point)) {
        return -1;
    }
    const float local_y = point.y - bounds_.y - kPaddingY + scroll_;
    if (local_y < 0.0f) {
        return -1;
    }
    float top = 0.0f;
    for (std::size_t index = 0; index < items_.size(); ++index) {
        const float height = RowHeight(index);
        if (local_y >= top && local_y < top + height) {
            return items_[index].separator ? -1 : static_cast<int>(index);
        }
        top += height;
    }
    return -1;
}

void ContextMenu::OnPointerEnter() noexcept {
    hovered_ = kNoItem;
}

void ContextMenu::OnPointerLeave() noexcept {
    hovered_ = kNoItem;
    pressed_ = false;
    Invalidate();
}

void ContextMenu::OnPointerMove(Point point) noexcept {
    int index = ItemAt(point);
    const std::uint32_t hovered = index < 0 ? kNoItem : static_cast<std::uint32_t>(index);
    if (hovered != hovered_) {
        hovered_ = hovered;
        Invalidate();
    }
}

void ContextMenu::OnPointerDown(Point point) noexcept {
    pressed_ = ItemAt(point) >= 0;
    Invalidate();
}

void ContextMenu::OnPointerUp(Point point) noexcept {
    const int index = ItemAt(point);
    const bool activate = pressed_ && index >= 0;
    pressed_ = false;
    Invalidate();
    if (activate) {
        Activate(index);
    }
}

AccessibleRole ContextMenu::AccessibilityRole() const noexcept {
    return AccessibleRole::Menu;
}

std::wstring ContextMenu::AccessibilityName() const {
    return L"Context menu";
}

Rect ContextMenu::AccessibilityMenuItemBounds(std::size_t index) const noexcept {
    if (index >= items_.size() || items_[index].separator) {
        return Rect{};
    }
    const float top = RowTop(index) - scroll_;
    const float visible_top = kPaddingY;
    const float visible_bottom = std::max(kPaddingY, bounds_.height - kPaddingY);
    const float clipped_top = std::max(top, visible_top);
    const float clipped_bottom = std::min(top + kItemHeight, visible_bottom);
    if (clipped_bottom <= clipped_top) {
        return Rect{};
    }
    return Rect{
        4.0f,
        clipped_top,
        std::max(0.0f, bounds_.width - 8.0f),
        clipped_bottom - clipped_top};
}

bool ContextMenu::InvokeAccessibilityMenuItem(std::size_t index) noexcept {
    if (index >= items_.size() || items_[index].separator) {
        return false;
    }
    Activate(static_cast<int>(index));
    return true;
}

void ContextMenu::CollectAccessibleMenuItems(
    std::vector<std::wstring>& items) const noexcept {
    for (const Item& item : items_) {
        if (!item.separator) {
            items.push_back(item.text);
        }
    }
}

}  // namespace nopeui
