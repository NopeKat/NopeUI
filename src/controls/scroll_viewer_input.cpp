#include "nopeui/controls/scroll_viewer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <algorithm>
#include <utility>

#include "scroll_viewer_internal.h"

namespace nopeui {

using namespace detail;

namespace {

bool ContainsPoint(const Rect& rect, Point point) noexcept {
    return point.x >= rect.x && point.x < rect.Right() &&
           point.y >= rect.y && point.y < rect.Bottom();
}
}  // namespace

Element* ScrollViewer::HitTestOverride(Point point) noexcept {
    const float band = kScrollbarHitBand;
    if (HasVerticalScrollbar() &&
        point.x >= bounds_.Right() - kScrollbarMargin - band) {
        return this;
    }
    if (HasHorizontalScrollbar() &&
        point.y >= bounds_.Bottom() - kScrollbarMargin - band) {
        return this;
    }
    if (child_) {
        return child_->HitTest(point);
    }
    return nullptr;
}

bool ScrollViewer::OnWheel(int delta) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool horizontal = HasHorizontalScrollbar() &&
        (!HasVerticalScrollbar() || shift);
    if (horizontal) {
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        const float step = lines == 0
            ? (bounds_.width - kScrollbarMargin * 2.0f) * 0.9f
            : static_cast<float>(lines) * kLineHeight;
        const float delta_pixels = step * static_cast<float>(delta) / 120.0f;
        const float next = std::clamp(
            offset_x_ - delta_pixels, 0.0f, MaxHorizontalOffset());
        if (next == offset_x_) {
            return false;
        }
        offset_x_ = next;
        ArrangeOverride(Size{bounds_.width, bounds_.height});
        Invalidate();
        return true;
    }
    if (!HasVerticalScrollbar()) {
        return false;
    }
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    const float step = lines == 0
        ? (bounds_.height - kScrollbarMargin * 2.0f) * 0.9f
        : static_cast<float>(lines) * kLineHeight;
    const float delta_pixels = step * static_cast<float>(delta) / 120.0f;
    const float next = std::clamp(
        offset_y_ - delta_pixels, 0.0f, MaxVerticalOffset());
    if (next == offset_y_) {
        return false;
    }
    offset_y_ = next;
    ArrangeOverride(Size{bounds_.width, bounds_.height});
    Invalidate();
    return true;
}

bool ScrollViewer::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    if (!HasVerticalScrollbar()) {
        if (!HasHorizontalScrollbar()) {
            return false;
        }
        const float page = std::max(24.0f, bounds_.width * 0.9f);
        switch (key) {
            case VK_PRIOR:
                SetHorizontalOffset(offset_x_ - page);
                return true;
            case VK_NEXT:
                SetHorizontalOffset(offset_x_ + page);
                return true;
            case VK_HOME:
                SetHorizontalOffset(0.0f);
                return true;
            case VK_END:
                SetHorizontalOffset(MaxHorizontalOffset());
                return true;
            default:
                return false;
        }
    }
    const float page = std::max(24.0f, bounds_.height * 0.9f);
    switch (key) {
        case VK_PRIOR:
            SetVerticalOffset(offset_y_ - page);
            return true;
        case VK_NEXT:
            SetVerticalOffset(offset_y_ + page);
            return true;
        case VK_HOME:
            SetVerticalOffset(0.0f);
            return true;
        case VK_END:
            SetVerticalOffset(MaxVerticalOffset());
            return true;
        default:
            return false;
    }
}

void ScrollViewer::OnPointerEnter() noexcept {
    if (!hovered_) {
        hovered_ = true;
        Invalidate();
    }
}

void ScrollViewer::OnPointerLeave() noexcept {
    if (drag_axis_ == DragAxis::None && hovered_) {
        hovered_ = false;
        Invalidate();
    }
}

void ScrollViewer::OnPointerDown(Point point) noexcept {
    if (!IsEnabled()) {
        return;
    }
    drag_axis_ = DragAxis::None;
    hovered_ = true;
    const Rect vertical = VerticalThumbRect();
    if (!vertical.IsEmpty() && ContainsPoint(vertical, point)) {
        drag_axis_ = DragAxis::Vertical;
        drag_start_y_ = point.y;
        drag_start_offset_y_ = offset_y_;
        Invalidate();
        return;
    }
    const Rect horizontal = HorizontalThumbRect();
    if (!horizontal.IsEmpty() && ContainsPoint(horizontal, point)) {
        drag_axis_ = DragAxis::Horizontal;
        drag_start_x_ = point.x;
        drag_start_offset_x_ = offset_x_;
    }
    Invalidate();
}

void ScrollViewer::OnPointerMove(Point point) noexcept {
    if (drag_axis_ == DragAxis::Vertical) {
        const Rect track = VerticalTrackRect();
        const float range = track.height - VerticalThumbRect().height;
        if (range <= 0.0f) {
            return;
        }
        const float delta =
            (point.y - drag_start_y_) / range * MaxVerticalOffset();
        SetVerticalOffset(drag_start_offset_y_ + delta);
    } else if (drag_axis_ == DragAxis::Horizontal) {
        const Rect track = HorizontalTrackRect();
        const float range = track.width - HorizontalThumbRect().width;
        if (range <= 0.0f) {
            return;
        }
        const float delta =
            (point.x - drag_start_x_) / range * MaxHorizontalOffset();
        SetHorizontalOffset(drag_start_offset_x_ + delta);
    }
}

void ScrollViewer::OnPointerUp(Point) noexcept {
    drag_axis_ = DragAxis::None;
    Invalidate();
}
}  // namespace nopeui
