// Covers the clamp style ramp used for type sizes and spacing.

#include "../test_check.h"

#include <cmath>

#include "nopeui/layout/fluid.h"

namespace {

bool Near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

}  // namespace

int main() {
    // Below and above the range the value is pinned to the ends.
    NOPEUI_CHECK(Near(nopeui::FluidValue(300.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 20.0f));
    NOPEUI_CHECK(Near(nopeui::FluidValue(600.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 20.0f));
    NOPEUI_CHECK(Near(nopeui::FluidValue(1200.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 24.0f));
    NOPEUI_CHECK(Near(nopeui::FluidValue(2400.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 24.0f));

    // Halfway through the range the value is halfway through the ramp.
    NOPEUI_CHECK(Near(nopeui::FluidValue(900.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 22.0f));
    NOPEUI_CHECK(Near(nopeui::FluidValue(800.0f, 600.0f, 1200.0f, 20.0f, 24.0f), 21.333f));

    // A decreasing ramp shrinks with the width.
    NOPEUI_CHECK(Near(nopeui::FluidValue(900.0f, 600.0f, 1200.0f, 40.0f, 20.0f), 30.0f));

    // Degenerate ranges do not divide by zero.
    NOPEUI_CHECK(Near(nopeui::FluidValue(900.0f, 800.0f, 800.0f, 20.0f, 24.0f), 20.0f));
    NOPEUI_CHECK(Near(nopeui::FluidValue(700.0f, 800.0f, 800.0f, 20.0f, 24.0f), 20.0f));

    return 0;
}
