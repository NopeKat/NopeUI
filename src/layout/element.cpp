#include "nopeui/layout/element.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>

#include <algorithm>
#include <iterator>
#include <string_view>

#include "nopeui/layout/attached.h"
#include "nopeui/theme/theme.h"

#include "element_internal.h"

namespace nopeui {

Element::~Element() {
    if (context_menu_ != nullptr) {
        context_menu_->Release();
        context_menu_ = nullptr;
    }
    if (popup_requester_ != nullptr) {
        popup_requester_->Release();
        popup_requester_ = nullptr;
    }
}

void Element::SetMargin(Thickness margin) noexcept {
    if (margin_ == margin) {
        return;
    }
    margin_ = margin;
    InvalidateLayout();
}

void Element::SetFluidMargin(float horizontal_fraction, float vertical_fraction) noexcept {
    const float horizontal = std::clamp(horizontal_fraction, 0.0f, 0.5f);
    const float vertical = std::clamp(vertical_fraction, 0.0f, 0.5f);
    if (fluid_margin_x_ == horizontal && fluid_margin_y_ == vertical) {
        return;
    }
    fluid_margin_x_ = horizontal;
    fluid_margin_y_ = vertical;
    InvalidateLayout();
}

Thickness Element::ResolvedMargin(Size reference) const noexcept {
    if (fluid_margin_x_ <= 0.0f && fluid_margin_y_ <= 0.0f) {
        return margin_;
    }
    const float horizontal = std::max(0.0f, reference.width) * fluid_margin_x_;
    const float vertical = std::max(0.0f, reference.height) * fluid_margin_y_;
    return Thickness{
        margin_.left + horizontal,
        margin_.top + vertical,
        margin_.right + horizontal,
        margin_.bottom + vertical};
}

void Element::SetWidth(float width) noexcept {
    const float value = std::max(0.0f, width);
    if (width_ == value) {
        return;
    }
    width_ = value;
    InvalidateLayout();
}

void Element::SetHeight(float height) noexcept {
    const float value = std::max(0.0f, height);
    if (height_ == value) {
        return;
    }
    height_ = value;
    InvalidateLayout();
}

void Element::SetMinWidth(float width) noexcept {
    const float value = std::max(0.0f, width);
    if (min_width_ == value) {
        return;
    }
    min_width_ = value;
    InvalidateLayout();
}

void Element::SetMinHeight(float height) noexcept {
    const float value = std::max(0.0f, height);
    if (min_height_ == value) {
        return;
    }
    min_height_ = value;
    InvalidateLayout();
}

void Element::SetMaxWidth(float width) noexcept {
    const float value = std::max(0.0f, width);
    if (max_width_ == value) {
        return;
    }
    max_width_ = value;
    InvalidateLayout();
}

void Element::SetMaxHeight(float height) noexcept {
    const float value = std::max(0.0f, height);
    if (max_height_ == value) {
        return;
    }
    max_height_ = value;
    InvalidateLayout();
}

void Element::SetHorizontalAlignment(HorizontalAlignment alignment) noexcept {
    if (horizontal_alignment_ == alignment) {
        return;
    }
    horizontal_alignment_ = alignment;
    InvalidateLayout();
}

void Element::SetVerticalAlignment(VerticalAlignment alignment) noexcept {
    if (vertical_alignment_ == alignment) {
        return;
    }
    vertical_alignment_ = alignment;
    InvalidateLayout();
}

Size Element::ApplyMeasureConstraints(Size available) noexcept {
    const Thickness margin = ResolvedMargin(available);
    Size content{
        std::max(0.0f, available.width - margin.Horizontal()),
        std::max(0.0f, available.height - margin.Vertical())};
    if (width_ > 0.0f) {
        content.width = std::min(content.width, width_);
    }
    if (height_ > 0.0f) {
        content.height = std::min(content.height, height_);
    }
    if (max_width_ > 0.0f) {
        content.width = std::min(content.width, max_width_);
    }
    if (max_height_ > 0.0f) {
        content.height = std::min(content.height, max_height_);
    }
    if (min_width_ > 0.0f) {
        content.width = std::max(content.width, min_width_);
    }
    if (min_height_ > 0.0f) {
        content.height = std::max(content.height, min_height_);
    }
    return content;
}

Size Element::ApplySizeConstraints(Size content) const noexcept {
    return Size{
        ClampWidth(content.width, width_, min_width_, max_width_),
        ClampHeight(content.height, height_, min_height_, max_height_)};
}

Rect Element::ResolveSlot(const Rect& slot) const noexcept {
    const Thickness margin = ResolvedMargin(Size{slot.width, slot.height});
    Rect content{
        slot.x + margin.left,
        slot.y + margin.top,
        std::max(0.0f, slot.width - margin.Horizontal()),
        std::max(0.0f, slot.height - margin.Vertical())};

    // A panel that hands the child an exact main size wins over the width the
    // child asked for, so a flex row can shrink or stretch it.
    const float explicit_width = forced_width_ > 0.0f ? forced_width_ : width_;
    const float explicit_height = forced_height_ > 0.0f ? forced_height_ : height_;

    float width = content_desired_.width;
    float height = content_desired_.height;
    if (explicit_width > 0.0f) {
        width = explicit_width;
    }
    if (explicit_height > 0.0f) {
        height = explicit_height;
    }
    width = ClampWidth(width, explicit_width, min_width_, max_width_);
    height = ClampHeight(height, explicit_height, min_height_, max_height_);

    float x = content.x;
    switch (horizontal_alignment_) {
        case HorizontalAlignment::Left:
            break;
        case HorizontalAlignment::Center:
            x = content.x + (content.width - width) / 2.0f;
            break;
        case HorizontalAlignment::Right:
            x = content.Right() - width;
            break;
        case HorizontalAlignment::Stretch:
            width = ClampWidth(content.width, explicit_width, min_width_, max_width_);
            break;
    }

    float y = content.y;
    switch (vertical_alignment_) {
        case VerticalAlignment::Top:
            break;
        case VerticalAlignment::Center:
            y = content.y + (content.height - height) / 2.0f;
            break;
        case VerticalAlignment::Bottom:
            y = content.Bottom() - height;
            break;
        case VerticalAlignment::Stretch:
            height = ClampHeight(content.height, explicit_height, min_height_, max_height_);
            break;
    }

    return Rect{x, y, width, height};
}

void Element::Measure(Size available) noexcept {
    if (!visible_) {
        content_desired_ = Size{};
        desired_ = Size{};
        return;
    }
    content_desired_ = MeasureOverride(ApplyMeasureConstraints(available));
    const Size content = ApplySizeConstraints(content_desired_);
    content_desired_ = content;
    // The fluid share resolves against the content itself here: the outer
    // slot is not known until arrange, and this keeps the desired size stable.
    const Thickness margin = ResolvedMargin(content);
    desired_ = Size{
        content.width + margin.Horizontal(),
        content.height + margin.Vertical()};
}

void Element::Arrange(const Rect& slot) noexcept {
    if (!visible_) {
        bounds_ = Rect{};
        return;
    }
    const Rect resolved = ResolveSlot(slot);
    const bool resized =
        resolved.width != bounds_.width || resolved.height != bounds_.height;
    const Size previous{bounds_.width, bounds_.height};
    bounds_ = resolved;
    if (resized) {
        OnSizeChanged(previous, Size{resolved.width, resolved.height});
    }
    ArrangeOverride(Size{bounds_.width, bounds_.height});
}

void Element::ArrangeWithSize(const Rect& slot, Size size) noexcept {
    // The override lives only for this call, so no stale size can leak into a
    // later pass from another panel.
    forced_width_ = std::max(0.0f, size.width);
    forced_height_ = std::max(0.0f, size.height);
    Arrange(slot);
    forced_width_ = 0.0f;
    forced_height_ = 0.0f;
}

void Element::ArrangeWithMainSize(
    const Rect& slot,
    float main_size,
    bool horizontal) noexcept {
    ArrangeWithSize(slot, horizontal ? Size{main_size, 0.0f} : Size{0.0f, main_size});
}

Size Element::ArrangeOverride(Size final_size) noexcept {
    return final_size;
}

bool Element::Contains(Point point) const noexcept {
    return point.x >= bounds_.x && point.x < bounds_.Right() &&
           point.y >= bounds_.y && point.y < bounds_.Bottom();
}

Element* Element::HitTest(Point point) noexcept {
    if (!visible_ || !enabled_ || !Contains(point)) {
        return nullptr;
    }
    Element* child = HitTestOverride(point);
    if (child != nullptr) {
        return child;
    }
    return this;
}

Element* Element::HitTestOverride(Point) noexcept {
    return nullptr;
}

void Element::Paint(ID2D1RenderTarget* target) noexcept {
    if (!visible_ || target == nullptr) {
        return;
    }
    PaintContent(target);
}

const Theme& Element::Colors() const noexcept {
    const Element* node = this;
    while (node->theme_ == nullptr && node->parent_ != nullptr) {
        node = node->parent_;
    }
    if (node->theme_ != nullptr) {
        return *node->theme_;
    }
    return LightTheme();
}

void Element::Invalidate() noexcept {
    Element* root = this;
    while (root->parent_ != nullptr) {
        root = root->parent_;
    }
    if (root->invalidate_) {
        root->invalidate_();
    }
}

void Element::InvalidateLayout() noexcept {
    Element* root = this;
    while (root->parent_ != nullptr) {
        root = root->parent_;
    }
    if (root->relayout_) {
        root->relayout_();
    } else if (root->invalidate_) {
        root->invalidate_();
    }
}

void Element::SetPopupHandler(
    std::function<void(Ref<Element>, Point)> show,
    std::function<void()> close) noexcept {
    popup_show_ = std::move(show);
    popup_close_ = std::move(close);
}

void Element::SetPopupClosedHandler(std::function<void()> handler) noexcept {
    popup_closed_ = std::move(handler);
}

void Element::NotifyPopupClosed() {
    // Take the recorded requester by raw pointer: the member is a raw pointer
    // because Ref<Element> would need a complete Element inside Element itself.
    Element* requester = popup_requester_;
    popup_requester_ = nullptr;
    if (requester == nullptr) {
        // The root itself may be the control that owns the popup.
        if (popup_closed_) {
            const std::function<void()> own = popup_closed_;
            own();
        }
        return;
    }
    if (requester->popup_closed_) {
        const std::function<void()> handler = requester->popup_closed_;
        handler();
    }
    requester->Release();
}

void Element::RequestPopup(Ref<Element> popup, Point anchor) {
    Element* root = this;
    while (root->parent_ != nullptr) {
        root = root->parent_;
    }
    if (root != this) {
        if (root->popup_requester_ != nullptr) {
            root->popup_requester_->Release();
        }
        this->AddRef();
        root->popup_requester_ = this;
    }
    if (root->popup_show_) {
        root->popup_show_(std::move(popup), anchor);
    }
}

void Element::RequestFocus() noexcept {
    Element* root = this;
    while (root->parent_ != nullptr) {
        root = root->parent_;
    }
    if (root->focus_request_) {
        root->focus_request_(this);
    }
}

void Element::RequestClosePopup() {
    Element* root = this;
    while (root->parent_ != nullptr) {
        root = root->parent_;
    }
    if (root->popup_close_) {
        root->popup_close_();
    }
}

void Element::CollectFocusable(std::vector<Element*>& elements) noexcept {    if (!enabled_ || !visible_) {
        return;
    }
    if (IsFocusable()) {
        elements.push_back(this);
    }
}

void Element::SetEnabled(bool enabled) noexcept {
    if (enabled_ == enabled) {
        return;
    }
    const bool old = enabled_;
    enabled_ = enabled;
    Invalidate();
    // Triggers and bindings watch this property, so report it like SetProperty.
    properties_.Raise(kIsEnabledProperty, PropertyValue(old), PropertyValue(enabled_));
}

void Element::SetVisible(bool visible) noexcept {
    if (visible_ == visible) {
        return;
    }
    visible_ = visible;
    if (!visible_) {
        bounds_ = Rect{};
        desired_ = Size{};
        content_desired_ = Size{};
    }
    InvalidateLayout();
    Invalidate();
}

void Element::OnCompositionStart() noexcept {
    OnImeStart();
}

void Element::OnCompositionUpdate(std::wstring_view text) noexcept {
    OnImeComposition(text);
}

void Element::OnCompositionCommit(std::wstring_view text) noexcept {
    OnImeResult(text);
}

void Element::OnCompositionCancel() noexcept {
    OnImeEnd();
}

Point Element::CandidateAnchor() const noexcept {
    return ImeCaretPoint();
}

TextInputOptions Element::InputOptions() const noexcept {
    return {};
}

bool Element::BubbleWheel(int delta) noexcept {
    Element* node = this;
    while (node != nullptr) {
        if (node->OnWheel(delta)) {
            return true;
        }
        node = node->parent_;
    }
    return false;
}

void Element::PushContentClip(ID2D1RenderTarget* target) noexcept {
    if (target == nullptr) {
        return;
    }
    target->PushAxisAlignedClip(
        D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
        D2D1_ANTIALIAS_MODE_ALIASED);
}

void Element::PopContentClip(ID2D1RenderTarget* target) noexcept {
    if (target != nullptr) {
        target->PopAxisAlignedClip();
    }
}

}  // namespace nopeui
