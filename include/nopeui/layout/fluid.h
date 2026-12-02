#ifndef NOPEUI_LAYOUT_FLUID_H_
#define NOPEUI_LAYOUT_FLUID_H_

#include <algorithm>

namespace nopeui {

// Linear interpolation that behaves like clamp() in CSS: below start_width the
// value stays at start_value, above end_width it stays at end_value, and in
// between it moves with the container. Use it for type sizes, line heights and
// spacing that should follow the window instead of jumping at a breakpoint.
inline float FluidValue(
    float width,
    float start_width,
    float end_width,
    float start_value,
    float end_value) noexcept {
    if (end_width <= start_width) {
        // A collapsed range has no ramp to walk; keep the value at its start.
        return start_value;
    }
    const float span = end_width - start_width;
    const float ratio = std::clamp((width - start_width) / span, 0.0f, 1.0f);
    return start_value + (end_value - start_value) * ratio;
}

}  // namespace nopeui

#endif  // NOPEUI_LAYOUT_FLUID_H_
