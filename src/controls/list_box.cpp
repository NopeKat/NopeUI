#include "nopeui/controls/list_box.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <algorithm>
#include <utility>

#include "nopeui/controls/list_box_item.h"
#include "nopeui/controls/scroll_viewer.h"

namespace nopeui {

namespace {
const std::wstring kEmptyText;
constexpr float kUnboundedHeight = 100000.0f;
}  // namespace

Ref<ListBox> ListBox::Create() noexcept {
    Ref<ListBox> box(new ListBox());
    box->Initialize();
    return box;
}

void ListBox::Initialize() noexcept {
    panel_ = VirtualizingPanel::Create();
    panel_->SetParent(this);
    panel_->SetItemHeight(item_height_);
    panel_->Generator().Configure(
        [] { return ListBoxItem::Create(L""); },
        [this](Element* element, std::size_t index) {
            auto* item = static_cast<ListBoxItem*>(element);
            item->SetOwner(this, index);
            item->SetTextStyle(item_text_style_);
            item->SetIcon(index < icons_.size() ? icons_[index] : kEmptyText);
            item->SetText(index < items_.size() ? items_[index] : kEmptyText);
            item->SetSelected(index == selected_);
        });
    panel_->SetOnSelectionChanged([this](std::size_t index) {
        SetSelectedIndex(index);
    });
    SetAccessibilityName(L"List");
}

void ListBox::SetItems(std::vector<std::wstring> items) noexcept {
    items_ = std::move(items);
    if (selected_ >= items_.size()) {
        selected_ = kNoItemIndex;
    }
    panel_->SetItemCount(items_.size());
    panel_->SetSelectedIndex(selected_);
    // Realized rows beyond the new count belong to removed items; recycle them
    // so a shorter list does not keep painting stale text.
    panel_->RefreshItems();
    UpdateRealizedSelection();
    InvalidateLayout();
}

void ListBox::SetItemIcons(std::vector<std::wstring> icons) noexcept {
    icons_ = std::move(icons);
    for (std::size_t index = 0; index < items_.size(); ++index) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            static_cast<ListBoxItem*>(container)->SetIcon(
                index < icons_.size() ? icons_[index] : kEmptyText);
        }
    }
    InvalidateLayout();
}

void ListBox::SetItemCount(std::size_t count) noexcept {    if (items_.size() == count) {
        return;
    }
    items_.resize(count);
    if (selected_ >= count) {
        selected_ = kNoItemIndex;
    }
    panel_->SetItemCount(count);
    panel_->SetSelectedIndex(selected_);
    UpdateRealizedSelection();
    InvalidateLayout();
}

void ListBox::SetItemText(std::size_t index, std::wstring text) noexcept {
    if (index >= items_.size()) {
        return;
    }
    items_[index] = std::move(text);
    Element* container = panel_->ContainerFor(index);
    if (container != nullptr) {
        static_cast<ListBoxItem*>(container)->SetText(items_[index]);
    }
}

const std::wstring& ListBox::ItemText(std::size_t index) const noexcept {
    return index < items_.size() ? items_[index] : kEmptyText;
}

void ListBox::SetItemHeight(float height) noexcept {
    const float next = height > 1.0f ? height : 1.0f;
    if (item_height_ == next) {
        return;
    }
    item_height_ = next;
    panel_->SetItemHeight(next);
    InvalidateLayout();
}

float ListBox::ItemHeight() const noexcept {
    return item_height_;
}

void ListBox::SetItemTextStyle(graphics::TextStyle style) noexcept {
    if (item_text_style_ == style) {
        return;
    }
    item_text_style_ = std::move(style);
    for (std::size_t index = 0; index < items_.size(); ++index) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            static_cast<ListBoxItem*>(container)->SetTextStyle(item_text_style_);
        }
    }
    InvalidateLayout();
}

void ListBox::SetExternalScroll(bool external) noexcept {
    if (external_scroll_ == external) {
        return;
    }
    external_scroll_ = external;
    panel_->SetExternalScroll(external);
    InvalidateLayout();
}

void ListBox::SetExternalViewport(
    Size viewport,
    float offset_x,
    float offset_y) noexcept {
    external_viewport_ = viewport;
    panel_->SetExternalViewport(viewport, offset_x, offset_y);
}

void ListBox::SetSelectedIndex(std::size_t index) noexcept {
    if (index >= items_.size()) {
        index = kNoItemIndex;
    }
    if (selected_ == index) {
        return;
    }
    selected_ = index;
    panel_->SetSelectedIndex(index);
    UpdateRealizedSelection();
    if (index != kNoItemIndex) {
        ScrollIndexIntoView(index);
    }
    NotifySelection();
    Invalidate();
}

void ListBox::ClearSelection() noexcept {
    SetSelectedIndex(kNoItemIndex);
}

void ListBox::SetScrollOffset(float offset) noexcept {
    panel_->SetScrollOffset(offset);
}

float ListBox::ScrollOffset() const noexcept {
    return panel_->ScrollOffset();
}

void ListBox::ScrollIndexIntoView(std::size_t index) noexcept {
    if (index >= items_.size()) {
        return;
    }
    const float top = static_cast<float>(index) * item_height_;
    const float bottom = top + item_height_;
    const float viewport = external_scroll_
        ? external_viewport_.height
        : panel_->Bounds().height;
    // Before the first layout the list has no viewport; scrolling "to fit"
    // against a zero viewport would push the first item out of view.
    if (viewport <= 0.0f) {
        return;
    }
    float offset = panel_->ScrollOffset();
    if (top < offset) {
        offset = top;
    } else if (bottom > offset + viewport) {
        offset = bottom - viewport;
    }
    if (external_scroll_) {
        auto* viewer = dynamic_cast<ScrollViewer*>(Parent());
        if (viewer != nullptr) {
            viewer->SetVerticalOffset(offset);
        }
        return;
    }
    panel_->SetScrollOffset(offset);
}

Element* ListBox::ContainerFor(std::size_t index) const noexcept {
    return panel_->ContainerFor(index);
}

void ListBox::MoveSelection(int delta) noexcept {
    if (items_.empty()) {
        return;
    }
    const std::size_t current = selected_ != kNoItemIndex ? selected_ : 0;
    const int next = std::clamp(
        static_cast<int>(current) + delta, 0, static_cast<int>(items_.size()) - 1);
    SetSelectedIndex(static_cast<std::size_t>(next));
}

bool ListBox::OnItemKeyDown(std::size_t index, unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    switch (key) {
        case VK_UP:
            MoveSelection(-1);
            return true;
        case VK_DOWN:
            MoveSelection(1);
            return true;
        case VK_HOME:
            SetSelectedIndex(0);
            return true;
        case VK_END:
            SetSelectedIndex(items_.empty() ? kNoItemIndex : items_.size() - 1);
            return true;
        case VK_RETURN:
        case VK_SPACE:
            SetSelectedIndex(index);
            return true;
        default:
            return false;
    }
}

bool ListBox::OnItemKeyUp(std::size_t, unsigned int) noexcept {
    return false;
}

void ListBox::UpdateRealizedSelection() noexcept {
    const auto range = panel_->VisibleRange();
    if (range.first == kNoItemIndex) {
        return;
    }
    for (std::size_t index = range.first;
         index <= range.second && index < items_.size();
         ++index) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            static_cast<ListBoxItem*>(container)->SetSelected(index == selected_);
        }
    }
}

void ListBox::NotifySelection() noexcept {
    if (selection_changed_) {
        selection_changed_(selected_);
    }
}

Size ListBox::MeasureOverride(Size available) noexcept {
    if (external_scroll_) {
        panel_->Measure(Size{available.width, kUnboundedHeight});
        return Size{available.width, panel_->DesiredSize().height};
    }
    float height = available.height;
    if (height > kUnboundedHeight) {
        height = item_height_ *
                 static_cast<float>(std::min<std::size_t>(items_.size(), 10));
    }
    panel_->Measure(Size{available.width, height});
    return Size{available.width, height};
}

Size ListBox::ArrangeOverride(Size final_size) noexcept {
    panel_->Arrange(Rect{bounds_.x, bounds_.y, final_size.width, final_size.height});
    return final_size;
}

void ListBox::PaintContent(ID2D1RenderTarget* target) noexcept {
    panel_->Paint(target);
}

Element* ListBox::HitTestOverride(Point point) noexcept {
    return panel_->HitTest(point);
}

void ListBox::CollectChildren(std::vector<Element*>& elements) noexcept {
    static_cast<Element*>(panel_.Get())->CollectChildren(elements);
}

void ListBox::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (IsEnabled()) {
        elements.push_back(this);
    }
}

bool ListBox::IsFocusable() const noexcept {
    return IsEnabled();
}

bool ListBox::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    switch (key) {
        case VK_UP:
            MoveSelection(-1);
            return true;
        case VK_DOWN:
            MoveSelection(1);
            return true;
        case VK_HOME:
            SetSelectedIndex(items_.empty() ? kNoItemIndex : 0);
            return true;
        case VK_END:
            SetSelectedIndex(items_.empty() ? kNoItemIndex : items_.size() - 1);
            return true;
        case VK_RETURN:
        case VK_SPACE:
            if (selected_ == kNoItemIndex && !items_.empty()) {
                SetSelectedIndex(0);
            }
            return true;
        default:
            return false;
    }
}

bool ListBox::OnKeyUp(unsigned int) noexcept {
    return false;
}

AccessibleRole ListBox::AccessibilityRole() const noexcept {
    return AccessibleRole::List;
}

std::wstring ListBox::AccessibilityName() const {
    return Element::AccessibilityName();
}

bool ListBox::HasAccessibilitySelection() const noexcept {
    return true;
}

bool ListBox::AccessibilityCanSelectMultiple() const noexcept {
    return false;
}

bool ListBox::AccessibilityIsSelectionRequired() const noexcept {
    return false;
}

void ListBox::CollectAccessibilitySelection(std::vector<Element*>& elements) noexcept {
    if (selected_ == kNoItemIndex) {
        return;
    }
    Element* container = panel_->ContainerFor(selected_);
    if (container != nullptr) {
        elements.push_back(container);
    }
}

}  // namespace nopeui
