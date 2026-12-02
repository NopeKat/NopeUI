#ifndef NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_
#define NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_

#include <functional>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"

namespace nopeui::samples {

// A page that swaps between a wide and a narrow layout when its own width
// crosses a breakpoint. The breakpoint defaults to 620 DIP and can be changed
// with SetBreakpoint before or after the first layout pass.
class AdaptivePage : public Border {
public:
    void SetNarrowLayout(std::function<void(bool)> handler) {
        narrow_layout_ = std::move(handler);
        if (bounds_.width > 0.0f) {
            Update(bounds_.width < breakpoint_);
        }
    }

    void SetBreakpoint(float width) noexcept {
        if (width <= 1.0f || width == breakpoint_) {
            return;
        }
        breakpoint_ = width;
        if (bounds_.width > 0.0f) {
            Update(bounds_.width < breakpoint_);
        }
    }

    float Breakpoint() const noexcept {
        return breakpoint_;
    }
    bool IsNarrow() const noexcept {
        return narrow_;
    }

protected:
    AdaptivePage() noexcept = default;

    void OnSizeChanged(Size, Size current) noexcept override {
        Update(current.width < breakpoint_);
    }

private:
    void Update(bool narrow) noexcept {
        if (narrow == narrow_) {
            return;
        }
        narrow_ = narrow;
        if (narrow_layout_) {
            narrow_layout_(narrow);
        }
    }

    float breakpoint_ = 620.0f;
    bool narrow_ = false;
    std::function<void(bool)> narrow_layout_;
};

}  // namespace nopeui::samples

#endif  // NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_
