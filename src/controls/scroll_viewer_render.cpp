#include "nopeui/controls/scroll_viewer.h"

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

#include "nopeui/theme/theme.h"

#include "scroll_viewer_internal.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;
using namespace detail;

namespace {

float ThumbSize(float track, float content, float viewport) noexcept {
    if (content <= viewport || track <= 0.0f) {
        return 0.0f;
    }
    return std::min(track, std::max(kMinThumbSize, track * viewport / content));
}
}  // namespace

Rect ScrollViewer::VerticalTrackRect() const noexcept {
    if (!HasVerticalScrollbar()) {
        return Rect{};
    }
    const float thickness = ScrollbarThickness();
    const float right_edge = bounds_.Right() - kScrollbarMargin;
    const float top = bounds_.y + kScrollbarMargin;
    const float bottom = bounds_.Bottom() - kScrollbarMargin -
        (HasHorizontalScrollbar() ? thickness + kScrollbarMargin : 0.0f);
    if (bottom <= top) {
        return Rect{};
    }
    return Rect{right_edge - thickness, top, thickness, bottom - top};
}

Rect ScrollViewer::VerticalThumbRect() const noexcept {
    const Rect track = VerticalTrackRect();
    if (track.IsEmpty()) {
        return Rect{};
    }
    const float thumb_height = ThumbSize(track.height, content_height_, bounds_.height);
    if (thumb_height <= 0.0f) {
        return Rect{};
    }
    const float range = track.height - thumb_height;
    const float max_offset = MaxVerticalOffset();
    const float progress = max_offset > 0.0f ? offset_y_ / max_offset : 0.0f;
    return Rect{
        track.x,
        track.y + progress * range,
        track.width,
        thumb_height};
}

Rect ScrollViewer::HorizontalTrackRect() const noexcept {
    if (!HasHorizontalScrollbar()) {
        return Rect{};
    }
    const float thickness = ScrollbarThickness();
    const float left = bounds_.x + kScrollbarMargin;
    const float right = bounds_.Right() - kScrollbarMargin -
        (HasVerticalScrollbar() ? thickness + kScrollbarMargin : 0.0f);
    const float bottom_edge = bounds_.Bottom() - kScrollbarMargin;
    if (right <= left) {
        return Rect{};
    }
    return Rect{left, bottom_edge - thickness, right - left, thickness};
}

Rect ScrollViewer::HorizontalThumbRect() const noexcept {
    const Rect track = HorizontalTrackRect();
    if (track.IsEmpty()) {
        return Rect{};
    }
    const float thumb_width = ThumbSize(track.width, content_width_, bounds_.width);
    if (thumb_width <= 0.0f) {
        return Rect{};
    }
    const float range = track.width - thumb_width;
    const float max_offset = MaxHorizontalOffset();
    const float progress = max_offset > 0.0f ? offset_x_ / max_offset : 0.0f;
    return Rect{
        track.x + progress * range,
        track.y,
        thumb_width,
        track.height};
}

void ScrollViewer::PaintContent(ID2D1RenderTarget* target) noexcept {
    PushContentClip(target);
    if (child_) {
        child_->Paint(target);
    }
    PopContentClip(target);

    const Theme& colors = Colors();
    const float radius = ScrollbarThickness() / 2.0f;

    const Rect vertical_track = VerticalTrackRect();
    const Rect vertical_thumb = VerticalThumbRect();
    const Rect horizontal_track = HorizontalTrackRect();
    const Rect horizontal_thumb = HorizontalThumbRect();

    ComPtr<ID2D1SolidColorBrush> track_brush;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.scrollbar_track), track_brush.GetAddressOf()))) {
        if (!vertical_track.IsEmpty()) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        vertical_track.x,
                        vertical_track.y,
                        vertical_track.Right(),
                        vertical_track.Bottom()),
                    radius,
                    radius),
                track_brush.Get());
        }
        if (!horizontal_track.IsEmpty()) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        horizontal_track.x,
                        horizontal_track.y,
                        horizontal_track.Right(),
                        horizontal_track.Bottom()),
                    radius,
                    radius),
                track_brush.Get());
        }
    }

    ComPtr<ID2D1SolidColorBrush> thumb_brush;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.scrollbar_thumb), thumb_brush.GetAddressOf()))) {
        if (!vertical_thumb.IsEmpty()) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        vertical_thumb.x,
                        vertical_thumb.y,
                        vertical_thumb.Right(),
                        vertical_thumb.Bottom()),
                    radius,
                    radius),
                thumb_brush.Get());
        }
        if (!horizontal_thumb.IsEmpty()) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        horizontal_thumb.x,
                        horizontal_thumb.y,
                        horizontal_thumb.Right(),
                        horizontal_thumb.Bottom()),
                    radius,
                    radius),
                thumb_brush.Get());
        }
    }
}
}  // namespace nopeui
