// The vblank wait that paces the commit is arithmetic on numbers the compositor
// reports. Pinning it through the real query makes the loop body depend on where
// the clock sits, so the arithmetic is exercised here on its own while the
// query stays a thin wrapper.

#include "../test_check.h"

#include "../../src/platform/present/detail.h"

#include <cmath>

namespace {

bool close_enough(double left, double right) {
    return std::fabs(left - right) < 0.001;
}

}  // namespace

int main() {
    // vblanks land every 1000 ticks and the clock reads 2500, so the next one is
    // 3100 and the loop body runs twice.
    NOPEUI_CHECK(close_enough(VblankWaitMilliseconds(1000, 100, 1000, 2500, 1000000), 2.1));
    // A clock that is already past the recorded vblank only steps once.
    NOPEUI_CHECK(close_enough(VblankWaitMilliseconds(1000, 100, 1000, 150, 1000000), 0.1));
    // A submit later than the next vblank clamps at zero instead of going
    // negative.
    NOPEUI_CHECK(close_enough(VblankWaitMilliseconds(5000, 100, 1000, 2500, 1000000), 0.0));
    // Numbers a broken timing query can hand over.
    NOPEUI_CHECK(VblankWaitMilliseconds(0, 0, 1000, 0, 1000000) == 0.0);
    NOPEUI_CHECK(VblankWaitMilliseconds(0, 100, 0, 0, 1000000) == 0.0);
    NOPEUI_CHECK(VblankWaitMilliseconds(0, 100, 1000, 0, 0) == 0.0);

    return 0;
}
