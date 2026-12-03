#include "nopeui/controls/scroll_viewer.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "nopeui/controls/virtual_scroll_host.h"

#include "scroll_viewer_internal.h"

namespace nopeui {

using namespace detail;

namespace {

const PropertyMetadata kScrollViewerProperties[] = {
    {L"VerticalOffset", PropertyValueType::Float, PropertyFlags::AffectsRender, PropertyValue(0.0f)},
    {L"HorizontalOffset", PropertyValueType::Float, PropertyFlags::AffectsRender, PropertyValue(0.0f)},
};

}  // namespace

Ref<ScrollViewer> ScrollViewer::Create() noexcept {
    return Ref<ScrollViewer>(new ScrollViewer());
}

void ScrollViewer::SetChild(Ref<Element> child) noexcept {
    child_ = std::move(child);
    if (child_) {
        child_->SetParent(this);
    }
    offset_x_ = 0.0f;
    offset_y_ = 0.0f;
    InvalidateLayout();
    Invalidate();
}

float ScrollViewer::MaxVerticalOffset() const noexcept {
    return std::max(0.0f, content_height_ - bounds_.height);
}

float ScrollViewer::MaxHorizontalOffset() const noexcept {
    return std::max(0.0f, content_width_ - bounds_.width);
}

bool ScrollViewer::HasVerticalScrollbar() const noexcept {
    return content_height_ > bounds_.height + 0.5f;
}

bool ScrollViewer::HasHorizontalScrollbar() const noexcept {
    return content_width_ > bounds_.width + 0.5f;
}

float ScrollViewer::ScrollbarThickness() const noexcept {
    return (hovered_ || drag_axis_ != DragAxis::None)
        ? kScrollbarHoverWidth
        : kScrollbarWidth;
}

void ScrollViewer::SetVerticalOffset(float offset) noexcept {
    const float clamped = std::clamp(offset, 0.0f, MaxVerticalOffset());
    if (clamped == offset_y_) {
        return;
    }
    offset_y_ = clamped;
    ArrangeOverride(Size{bounds_.width, bounds_.height});
    Invalidate();
}

void ScrollViewer::SetHorizontalOffset(float offset) noexcept {
    const float clamped = std::clamp(offset, 0.0f, MaxHorizontalOffset());
    if (clamped == offset_x_) {
        return;
    }
    offset_x_ = clamped;
    ArrangeOverride(Size{bounds_.width, bounds_.height});
    Invalidate();
}

Size ScrollViewer::MeasureOverride(Size available) noexcept {
    if (!child_) {
        content_width_ = 0.0f;
        content_height_ = 0.0f;
        return Size{available.width, available.height};
    }
    child_->Measure(Size{available.width, kUnboundedHeight});
    const Size content = child_->DesiredSize();
    content_width_ = content.width;
    content_height_ = content.height;
    return Size{
        std::min(content.width, available.width),
        std::min(content.height, available.height)};
}

Size ScrollViewer::ArrangeOverride(Size final_size) noexcept {
    offset_x_ = std::clamp(offset_x_, 0.0f, std::max(0.0f, content_width_ - final_size.width));
    offset_y_ = std::clamp(offset_y_, 0.0f, std::max(0.0f, content_height_ - final_size.height));
    if (child_) {
        const Size content = child_->DesiredSize();
        const float width = std::max(final_size.width, content.width);
        const float height = std::max(final_size.height, content.height);
        auto* host = dynamic_cast<VirtualScrollHost*>(child_.Get());
        if (host != nullptr && !host->HandlesOwnScroll()) {
            host->SetExternalViewport(
                Size{final_size.width, final_size.height},
                offset_x_,
                offset_y_);
            child_->Arrange(Rect{
                bounds_.x,
                bounds_.y,
                width,
                height});
        } else {
            child_->Arrange(Rect{
                bounds_.x - offset_x_,
                bounds_.y - offset_y_,
                width,
                height});
        }
    }
    return final_size;
}

void ScrollViewer::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (!IsEnabled()) {
        return;
    }
    if (child_) {
        child_->CollectFocusable(elements);
    }
}

void ScrollViewer::CollectChildren(std::vector<Element*>& elements) noexcept {
    if (child_) {
        elements.push_back(child_.Get());
    }
}

void ScrollViewer::BringChildIntoView(const Element* descendant) noexcept {
    if (descendant == nullptr) {
        return;
    }
    const Rect target = descendant->Bounds();
    float next_x = offset_x_;
    float next_y = offset_y_;

    const float content_top = target.y - (bounds_.y - offset_y_);
    const float content_bottom = content_top + target.height;
    if (content_top < 0.0f) {
        next_y -= content_top;
    } else if (content_bottom > bounds_.height) {
        next_y += content_bottom - bounds_.height;
    }

    const float content_left = target.x - (bounds_.x - offset_x_);
    const float content_right = content_left + target.width;
    if (content_left < 0.0f) {
        next_x -= content_left;
    } else if (content_right > bounds_.width) {
        next_x += content_right - bounds_.width;
    }

    next_x = std::clamp(next_x, 0.0f, MaxHorizontalOffset());
    next_y = std::clamp(next_y, 0.0f, MaxVerticalOffset());
    if (next_x == offset_x_ && next_y == offset_y_) {
        return;
    }
    offset_x_ = next_x;
    offset_y_ = next_y;
    ArrangeOverride(Size{bounds_.width, bounds_.height});
}

const PropertyMetadata* ScrollViewer::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kScrollViewerProperties);
    }
    return kScrollViewerProperties;
}

bool ScrollViewer::GetControlProperty(
    std::wstring_view name,
    PropertyValue* value) const noexcept {
    if (name == L"VerticalOffset") {
        *value = PropertyValue(offset_y_);
        return true;
    }
    if (name == L"HorizontalOffset") {
        *value = PropertyValue(offset_x_);
        return true;
    }
    return false;
}

bool ScrollViewer::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    float offset = 0.0f;
    if (!value.AsFloat(&offset)) {
        return false;
    }
    if (name == L"VerticalOffset") {
        SetVerticalOffset(offset);
        return true;
    }
    if (name == L"HorizontalOffset") {
        SetHorizontalOffset(offset);
        return true;
    }
    return false;
}

bool ScrollViewer::HasAccessibilityScroll() const noexcept {
    return true;
}

bool ScrollViewer::AccessibilityHorizontallyScrollable() const noexcept {
    return HasHorizontalScrollbar();
}

bool ScrollViewer::AccessibilityVerticallyScrollable() const noexcept {
    return HasVerticalScrollbar();
}

double ScrollViewer::AccessibilityHorizontalScrollPercent() const noexcept {
    const float maximum = MaxHorizontalOffset();
    return maximum > 0.0f
        ? static_cast<double>(offset_x_ / maximum * 100.0f)
        : -1.0;
}

double ScrollViewer::AccessibilityVerticalScrollPercent() const noexcept {
    const float maximum = MaxVerticalOffset();
    return maximum > 0.0f
        ? static_cast<double>(offset_y_ / maximum * 100.0f)
        : -1.0;
}

double ScrollViewer::AccessibilityHorizontalViewSize() const noexcept {
    return content_width_ > 0.0f
        ? static_cast<double>(
              std::min(100.0f, bounds_.width / content_width_ * 100.0f))
        : 100.0;
}

double ScrollViewer::AccessibilityVerticalViewSize() const noexcept {
    return content_height_ > 0.0f
        ? static_cast<double>(
              std::min(100.0f, bounds_.height / content_height_ * 100.0f))
        : 100.0;
}

bool ScrollViewer::SetAccessibilityScrollPercent(
    double horizontal,
    double vertical) noexcept {
    bool changed = false;
    if (horizontal >= 0.0 && HasHorizontalScrollbar()) {
        SetHorizontalOffset(
            MaxHorizontalOffset() * static_cast<float>(horizontal) / 100.0f);
        changed = true;
    }
    if (vertical >= 0.0 && HasVerticalScrollbar()) {
        SetVerticalOffset(
            MaxVerticalOffset() * static_cast<float>(vertical) / 100.0f);
        changed = true;
    }
    return changed;
}

bool ScrollViewer::ScrollAccessibilityHorizontal(double percent_delta) noexcept {
    if (!HasHorizontalScrollbar()) {
        return false;
    }
    const float target = offset_x_ +
        MaxHorizontalOffset() * static_cast<float>(percent_delta) / 100.0f;
    SetHorizontalOffset(target);
    return true;
}

bool ScrollViewer::ScrollAccessibilityVertical(double percent_delta) noexcept {
    if (!HasVerticalScrollbar()) {
        return false;
    }
    const float target = offset_y_ +
        MaxVerticalOffset() * static_cast<float>(percent_delta) / 100.0f;
    SetVerticalOffset(target);
    return true;
}

bool ScrollViewer::RemoveChild(Element* child) noexcept {
    if (child == nullptr || child_.Get() != child) {
        return false;
    }
    child->SetParent(nullptr);
    child_.Reset();
    InvalidateLayout();
    return true;
}

void ScrollViewer::ClearChildren() noexcept {
    if (!child_) {
        return;
    }
    child_->SetParent(nullptr);
    child_.Reset();
    InvalidateLayout();
}

bool ScrollViewer::InsertChild(std::size_t index, Ref<Element> child) noexcept {
    if (!child || index != 0) {
        return false;
    }
    SetChild(std::move(child));
    return true;
}}  // namespace nopeui
