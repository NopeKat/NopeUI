// A platform package a test can hand to nopeui_platform_set.
//
// It owns no desktop: surfaces come from the built-in offscreen backend, which
// the fake forwards to and counts, and the loop returns immediately instead of
// pumping messages. That is enough to drive the whole ABI - windows, content,
// painting and pixels - with no window manager in sight.
#ifndef NOPEUI_TEST_FAKE_PLATFORM_H_
#define NOPEUI_TEST_FAKE_PLATFORM_H_

#include "nopeui_c/platform.h"

namespace nopeui::test {

const nopeui_platform* FakePlatform() noexcept;

// Presents the fake has forwarded since the last reset.
int FakePresentCount() noexcept;

// Runs the fake's text stack shaped and painted since the last reset. A run of
// zero shapes means the engine kept its own text despite the package.
int FakeTextShapeCount() noexcept;
int FakeTextDrawCount() noexcept;
// Whether the last text draw received the engine's render target.
bool FakeTextDrawSawTarget() noexcept;

void FakeReset() noexcept;

}  // namespace nopeui::test

#endif  // NOPEUI_TEST_FAKE_PLATFORM_H_
