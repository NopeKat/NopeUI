#ifndef NOPEUI_PLATFORM_HOST_OVERLAY_ROOT_H_
#define NOPEUI_PLATFORM_HOST_OVERLAY_ROOT_H_

#include <algorithm>
#include <cstdint>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/base/ref.h"
#include "nopeui/layout/element.h"

namespace nopeui {

class OverlayRoot final : public Element {
public:
    static Ref<OverlayRoot> Create() noexcept {
        return Ref<OverlayRoot>(new OverlayRoot());
    }

    void SetPrimaryContent(Ref<Element> content) noexcept {
        if (content_) {
            content_->SetParent(nullptr);
        }
        content_ = std::move(content);
        if (content_) {
            content_->SetParent(this);
        }
        InvalidateLayout();
    }

    void SetPopup(Ref<Element> popup, Point anchor) noexcept {
        ++generation_;
        if (popup_) {
            popup_->SetParent(nullptr);
        }
        popup_ = std::move(popup);
        anchor_ = anchor;
        if (popup_) {
            popup_->SetParent(this);
        }
        InvalidateLayout();
    }

    void ClearPopup() noexcept {
        ++generation_;
        if (popup_) {
            popup_->SetParent(nullptr);
        }
        popup_.Reset();
        popup_bounds_ = Rect{};
        InvalidateLayout();
    }

    std::uint64_t Generation() const noexcept {
        return generation_;
    }

    Element* Popup() const noexcept {
        return popup_.Get();
    }

    bool HasPopup() const noexcept {
        return static_cast<bool>(popup_);
    }

    bool PopupContains(Point point) const noexcept {
        return popup_ && !popup_bounds_.IsEmpty() &&
               point.x >= popup_bounds_.x && point.x < popup_bounds_.Right() &&
               point.y >= popup_bounds_.y && point.y < popup_bounds_.Bottom();
    }

    const Rect& PopupBounds() const noexcept {
        return popup_bounds_;
    }

    void GatherFocusables(std::vector<Element*>& elements) noexcept {
        CollectFocusable(elements);
    }

protected:
    Size MeasureOverride(Size available) noexcept override {
        if (content_) {
            content_->Measure(available);
        }
        if (popup_) {
            popup_->Measure(Size{available.width, available.height});
        }
        return available;
    }

    Size ArrangeOverride(Size final_size) noexcept override {
        if (content_) {
            content_->Arrange(Rect{0.0f, 0.0f, final_size.width, final_size.height});
        }
        if (popup_) {
            const Size desired = popup_->DesiredSize();
            const float width = std::min(desired.width, final_size.width);
            const float height = std::min(desired.height, final_size.height);
            const float max_x = std::max(0.0f, final_size.width - width);
            const float max_y = std::max(0.0f, final_size.height - height);
            const float x = std::min(std::max(anchor_.x, 0.0f), max_x);
            const float y = std::min(std::max(anchor_.y, 0.0f), max_y);
            popup_bounds_ = Rect{x, y, width, height};
            popup_->Arrange(popup_bounds_);
        }
        return final_size;
    }

    void PaintContent(ID2D1RenderTarget* target) noexcept override {
        if (content_) {
            content_->Paint(target);
        }
        if (popup_) {
            popup_->Paint(target);
        }
    }

    Element* HitTestOverride(Point point) noexcept override {
        if (popup_ && PopupContains(point)) {
            Element* hit = popup_->HitTest(point);
            if (hit != nullptr) {
                return hit;
            }
        }
        if (content_) {
            return content_->HitTest(point);
        }
        return nullptr;
    }

    void CollectFocusable(std::vector<Element*>& elements) noexcept override {
        if (!IsEnabled()) {
            return;
        }
        if (popup_) {
            popup_->CollectFocusable(elements);
        } else if (content_) {
            content_->CollectFocusable(elements);
        }
    }

    void CollectChildren(std::vector<Element*>& elements) noexcept override {
        if (content_) {
            elements.push_back(content_.Get());
        }
        if (popup_) {
            elements.push_back(popup_.Get());
        }
    }

private:
    OverlayRoot() noexcept = default;

    Ref<Element> content_;
    Ref<Element> popup_;
    Point anchor_{};
    Rect popup_bounds_{};
    std::uint64_t generation_ = 0;
};

}  // namespace nopeui

#endif
