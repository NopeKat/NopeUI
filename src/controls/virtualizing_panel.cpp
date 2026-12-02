#include "nopeui/controls/virtualizing_panel.h"

#include <algorithm>
#include <utility>

namespace nopeui {

Ref<VirtualizingPanel> VirtualizingPanel::Create() noexcept {
    return Ref<VirtualizingPanel>(new VirtualizingPanel());
}

void VirtualizingPanel::SetItemCount(std::size_t count) noexcept {
    if (item_count_ == count) {
        return;
    }
    item_count_ = count;
    if (selected_ >= count) {
        selected_ = kNoItemIndex;
    }
    scroll_offset_ = std::clamp(scroll_offset_, 0.0f, MaxScrollOffset());
    InvalidateLayout();
}

void VirtualizingPanel::SetItemHeight(float height) noexcept {
    const float next = height > 1.0f ? height : 1.0f;
    if (item_height_ == next) {
        return;
    }
    item_height_ = next;
    scroll_offset_ = std::clamp(scroll_offset_, 0.0f, MaxScrollOffset());
    InvalidateLayout();
}

float VirtualizingPanel::MaxScrollOffset() const noexcept {
    const float extent = static_cast<float>(item_count_) * item_height_;
    return std::max(0.0f, extent - ViewportHeight());
}

float VirtualizingPanel::ViewportHeight() const noexcept {
    return external_scroll_ ? external_viewport_.height : bounds_.height;
}

void VirtualizingPanel::SetExternalViewport(
    Size viewport,
    float offset_x,
    float offset_y) noexcept {
    external_viewport_ = viewport;
    scroll_offset_x_ = offset_x > 0.0f ? offset_x : 0.0f;
    scroll_offset_ = std::clamp(offset_y, 0.0f, MaxScrollOffset());
}

void VirtualizingPanel::RefreshItems() noexcept {
    generator_.RecycleAll();
    visible_ = std::pair<std::size_t, std::size_t>{kNoItemIndex, kNoItemIndex};
    InvalidateLayout();
}

void VirtualizingPanel::SetScrollOffset(float offset) noexcept {
    const float next = std::clamp(offset, 0.0f, MaxScrollOffset());
    if (next == scroll_offset_) {
        return;
    }
    scroll_offset_ = next;
    InvalidateLayout();
}

std::pair<std::size_t, std::size_t> VirtualizingPanel::VisibleRange() const noexcept {
    return VisibleIndexRange(
        ViewportHeight(), scroll_offset_, item_height_, item_count_, overscan_);
}

void VirtualizingPanel::SetSelectedIndex(std::size_t index) noexcept {
    if (index >= item_count_) {
        index = kNoItemIndex;
    }
    if (selected_ == index) {
        return;
    }
    selected_ = index;
    Invalidate();
    if (selection_changed_) {
        selection_changed_(selected_);
    }
}

void VirtualizingPanel::RealizeVisible() noexcept {
    visible_ = VisibleRange();
    if (visible_.first == kNoItemIndex) {
        generator_.RecycleOutside(0, kNoItemIndex - 1);
        return;
    }
    generator_.RecycleOutside(visible_.first, visible_.second);
    for (std::size_t index = visible_.first; index <= visible_.second; ++index) {
        Element* container = generator_.Realize(index);
        if (container != nullptr) {
            container->SetParent(this);
        }
    }
}

Size VirtualizingPanel::MeasureOverride(Size available) noexcept {
    if (external_scroll_) {
        return Size{
            (std::max)(available.width, content_width_),
            static_cast<float>(item_count_) * item_height_};
    }
    const float height = item_count_ == 0
        ? 0.0f
        : (std::min)(available.height, item_height_);
    return Size{available.width, height};
}

Size VirtualizingPanel::ArrangeOverride(Size final_size) noexcept {
    RealizeVisible();
    for (std::size_t index = visible_.first;
         index <= visible_.second && index < item_count_;
         ++index) {
        Element* container = generator_.ContainerFor(index);
        if (container == nullptr) {
            continue;
        }
        const float y = bounds_.y +
                        static_cast<float>(index) * item_height_ - scroll_offset_;
        container->Arrange(Rect{
            bounds_.x - scroll_offset_x_,
            y,
            bounds_.width,
            item_height_});
    }
    return final_size;
}

void VirtualizingPanel::PaintContent(ID2D1RenderTarget* target) noexcept {
    PushContentClip(target);
    for (std::size_t index = visible_.first;
         index <= visible_.second && index < item_count_;
         ++index) {
        Element* container = generator_.ContainerFor(index);
        if (container != nullptr) {
            container->Paint(target);
        }
    }
    PopContentClip(target);
}

Element* VirtualizingPanel::HitTestOverride(Point point) noexcept {
    if (visible_.first == kNoItemIndex) {
        return Element::HitTestOverride(point);
    }
    for (std::size_t index = visible_.second + 1; index-- > visible_.first;) {
        Element* container = generator_.ContainerFor(index);
        if (container != nullptr) {
            Element* hit = container->HitTest(point);
            if (hit != nullptr && hit != this) {
                return hit;
            }
        }
        if (index == visible_.first) {
            break;
        }
    }
    return Element::HitTestOverride(point);
}

void VirtualizingPanel::CollectChildren(std::vector<Element*>& elements) noexcept {
    for (std::size_t index = visible_.first;
         index <= visible_.second && index < item_count_;
         ++index) {
        Element* container = generator_.ContainerFor(index);
        if (container != nullptr) {
            elements.push_back(container);
        }
    }
}

void VirtualizingPanel::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (!IsEnabled()) {
        return;
    }
    for (std::size_t index = visible_.first;
         index <= visible_.second && index < item_count_;
         ++index) {
        Element* container = generator_.ContainerFor(index);
        if (container != nullptr) {
            container->CollectFocusable(elements);
        }
    }
}

bool VirtualizingPanel::OnWheel(int delta) noexcept {
    if (!IsEnabled() || delta == 0 || external_scroll_) {
        return false;
    }
    const float step = static_cast<float>(delta) / 120.0f * 3.0f * item_height_;
    const float next = std::clamp(
        scroll_offset_ - step, 0.0f, MaxScrollOffset());
    if (next == scroll_offset_) {
        return false;
    }
    scroll_offset_ = next;
    InvalidateLayout();
    return true;
}

void VirtualizingPanel::OnPointerDown(Point point) noexcept {
    Element* hit = HitTestOverride(point);
    if (hit == nullptr || hit == this) {
        return;
    }
    const std::size_t index = generator_.IndexOf(hit);
    if (index != kNoItemIndex) {
        SetSelectedIndex(index);
    }
}

}  // namespace nopeui
