#ifndef NOPEUI_CONTROLS_ADAPTIVE_PANEL_H_
#define NOPEUI_CONTROLS_ADAPTIVE_PANEL_H_

#include <functional>

#include "nopeui/base/geometry.h"
#include "nopeui/base/ref.h"
#include "nopeui/controls/border.h"

namespace nopeui {

// Width bands a panel lays itself out in. Narrow drops the side pane, medium
// keeps it at a reduced width, wide is the full three-column arrangement.
enum class WidthTier { Narrow, Medium, Wide };

// A border that reflows on its own width instead of the window's, so a card
// dropped into a two-column grid reacts to the cell it landed in. The narrow
// breakpoint defaults to 620 DIP and the medium one to 1000 DIP; both can be
// changed with SetBreakpoints before or after the first layout pass.
class AdaptivePanel : public Border {
public:
    static Ref<AdaptivePanel> Create() noexcept {
        return Ref<AdaptivePanel>(new AdaptivePanel());
    }

    // Narrow-versus-not, kept for panels that only need the two states.
    void SetNarrowLayout(std::function<void(bool)> handler) {
        narrow_layout_ = std::move(handler);
        if (bounds_.width > 0.0f) {
            Update(bounds_.width, bounds_.height);
        }
    }

    // Full three-band layout.
    void SetTierLayout(std::function<void(WidthTier)> handler) {
        tier_layout_ = std::move(handler);
        if (bounds_.width > 0.0f) {
            Update(bounds_.width, bounds_.height);
        }
    }

    // Called on every size change with both dimensions, before the width only
    // handler and the band handler. Use it for a container query that needs the
    // height as well, for example a taller card that can afford two columns.
    void SetSizeLayout(std::function<void(float, float)> handler) {
        size_layout_ = std::move(handler);
        if (bounds_.width > 0.0f || bounds_.height > 0.0f) {
            size_layout_(bounds_.width, bounds_.height);
        }
    }

    // Called on every width change, before the tier handler, so type sizes and
    // spacing can flow with the container instead of stepping at a breakpoint.
    void SetResizeLayout(std::function<void(float)> handler) {
        resize_layout_ = std::move(handler);
        if (bounds_.width > 0.0f) {
            resize_layout_(bounds_.width);
        }
    }

    void SetBreakpoint(float width) noexcept {
        SetBreakpoints(width, medium_breakpoint_);
    }

    // A panel shorter than this cannot afford its width band, so it drops one
    // band: wide becomes medium, medium becomes narrow. Zero turns it off.
    void SetHeightBreakpoint(float height) noexcept {
        const float value = height > 1.0f ? height : 0.0f;
        if (value == height_breakpoint_) {
            return;
        }
        height_breakpoint_ = value;
        if (bounds_.width > 0.0f) {
            Update(bounds_.width, bounds_.height);
        }
    }

    float HeightBreakpoint() const noexcept {
        return height_breakpoint_;
    }

    // The band for a size, in one call, so a two axis rule can be checked
    // without going through the panel's own size.
    WidthTier SizeTier(float width, float height) const noexcept {
        WidthTier tier = BandFor(width);
        if (height_breakpoint_ > 0.0f && height < height_breakpoint_) {
            if (tier == WidthTier::Wide) {
                tier = WidthTier::Medium;
            } else if (tier == WidthTier::Medium) {
                tier = WidthTier::Narrow;
            }
        }
        return tier;
    }

    void SetBreakpoints(float narrow_below, float medium_below) noexcept {
        if (narrow_below <= 1.0f || medium_below <= narrow_below) {
            return;
        }
        if (narrow_below == breakpoint_ && medium_below == medium_breakpoint_) {
            return;
        }
        breakpoint_ = narrow_below;
        medium_breakpoint_ = medium_below;
        if (bounds_.width > 0.0f) {
            Update(bounds_.width, bounds_.height);
        }
    }

    float Breakpoint() const noexcept {
        return breakpoint_;
    }
    float MediumBreakpoint() const noexcept {
        return medium_breakpoint_;
    }
    WidthTier Tier() const noexcept {
        return tier_;
    }
    bool IsNarrow() const noexcept {
        return tier_ == WidthTier::Narrow;
    }

protected:
    AdaptivePanel() noexcept = default;

    void OnSizeChanged(Size, Size current) noexcept override {
        if (current.width == last_width_ && current.height == last_height_) {
            return;
        }
        // A resize arrives in the middle of an arrange pass, and the handlers
        // are free to reconfigure children. Running them here would leave the
        // parent with the sizes it measured a moment ago, so the size is only
        // recorded now and the handlers run at the start of the next pass.
        last_width_ = current.width;
        last_height_ = current.height;
        has_pending_ = true;
        InvalidateLayout();
    }

    Size MeasureOverride(Size available) noexcept override {
        ApplyPending();
        return Border::MeasureOverride(available);
    }

    Size ArrangeOverride(Size final_size) noexcept override {
        ApplyPending();
        return Border::ArrangeOverride(final_size);
    }

private:
    void ApplyPending() noexcept {
        if (!has_pending_) {
            return;
        }
        has_pending_ = false;
        if (size_layout_) {
            size_layout_(last_width_, last_height_);
        }
        if (resize_layout_ && last_width_ != resize_width_) {
            resize_width_ = last_width_;
            resize_layout_(last_width_);
        }
        Update(last_width_, last_height_);
    }

    WidthTier BandFor(float width) const noexcept {
        if (width < breakpoint_) {
            return WidthTier::Narrow;
        }
        return width < medium_breakpoint_ ? WidthTier::Medium : WidthTier::Wide;
    }

    void Update(float width, float height) noexcept {
        const WidthTier tier = SizeTier(width, height);
        if (tier == tier_) {
            return;
        }
        const bool was_narrow = tier_ == WidthTier::Narrow;
        tier_ = tier;
        if (tier_layout_) {
            tier_layout_(tier);
        }
        const bool narrow = tier == WidthTier::Narrow;
        if (narrow_layout_ && narrow != was_narrow) {
            narrow_layout_(narrow);
        }
    }

    float breakpoint_ = 620.0f;
    float medium_breakpoint_ = 1000.0f;
    float height_breakpoint_ = 0.0f;
    float last_width_ = -1.0f;
    float last_height_ = -1.0f;
    // The width that was last handed to the width only handler, so a height
    // change does not repeat it.
    float resize_width_ = -1.0f;
    bool has_pending_ = false;
    WidthTier tier_ = WidthTier::Wide;
    std::function<void(bool)> narrow_layout_;
    std::function<void(WidthTier)> tier_layout_;
    std::function<void(float)> resize_layout_;
    std::function<void(float, float)> size_layout_;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_ADAPTIVE_PANEL_H_
