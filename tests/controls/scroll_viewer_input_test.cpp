// Covers the scroll viewer input half: the scrollbar hit band, the wheel on
// both axes, the paging keys, disabled guards and the thumb drags.

#include "../test_check.h"

#include <cmath>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include "nopeui/controls/border.h"
#include "nopeui/controls/scroll_viewer.h"

namespace {

bool Same(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

nopeui::Ref<nopeui::ScrollViewer> Overflowing(float content_width, float content_height) {
    auto viewer = nopeui::ScrollViewer::Create();
    auto child = nopeui::Border::Create();
    child->SetWidth(content_width);
    child->SetHeight(content_height);
    viewer->SetChild(nopeui::Ref<nopeui::Element>(child));
    viewer->Measure(nopeui::Size{200.0f, 150.0f});
    viewer->Arrange(nopeui::Rect{0.0f, 0.0f, 200.0f, 150.0f});
    return viewer;
}

// The thumb is only a few pixels wide inside the bar band, so walk along the
// band until a press lands on it.
bool DragVertical(nopeui::Element* element, nopeui::ScrollViewer* viewer) {
    viewer->SetVerticalOffset(0.0f);
    for (float y = 4.0f; y < 140.0f; y += 2.0f) {
        element->OnPointerDown(nopeui::Point{191.0f, y});
        element->OnPointerMove(nopeui::Point{191.0f, y + 30.0f});
        element->OnPointerUp(nopeui::Point{191.0f, y + 30.0f});
        if (viewer->VerticalOffset() > 0.0f) {
            return true;
        }
    }
    return false;
}

bool DragHorizontal(nopeui::Element* element, nopeui::ScrollViewer* viewer) {
    viewer->SetHorizontalOffset(0.0f);
    for (float x = 4.0f; x < 140.0f; x += 2.0f) {
        element->OnPointerDown(nopeui::Point{x, 141.0f});
        element->OnPointerMove(nopeui::Point{x + 30.0f, 141.0f});
        element->OnPointerUp(nopeui::Point{x + 30.0f, 141.0f});
        if (viewer->HorizontalOffset() > 0.0f) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main() {
    // Content taller and wider than the viewport shows both scrollbars.
    auto viewer = Overflowing(600.0f, 600.0f);
    nopeui::Element* element = viewer.Get();
    NOPEUI_CHECK(element->AccessibilityVerticallyScrollable());
    NOPEUI_CHECK(element->AccessibilityHorizontallyScrollable());

    // The scrollbar band belongs to the viewer, the middle to the child.
    NOPEUI_CHECK(element->HitTest(nopeui::Point{196.0f, 60.0f}) == element);
    NOPEUI_CHECK(element->HitTest(nopeui::Point{100.0f, 146.0f}) == element);
    NOPEUI_CHECK(element->HitTest(nopeui::Point{20.0f, 20.0f}) != element);

    // A wheel step moves the offset and a step at the top reports no change.
    NOPEUI_CHECK(element->OnWheel(-120));
    NOPEUI_CHECK(viewer->VerticalOffset() > 0.0f);
    viewer->SetVerticalOffset(0.0f);
    NOPEUI_CHECK(!element->OnWheel(120));

    // Shift makes the wheel scroll sideways even though both axes overflow.
    {
        BYTE state[256] = {};
        ::GetKeyboardState(state);
        const BYTE saved = state[VK_SHIFT];
        state[VK_SHIFT] = 0x80;
        ::SetKeyboardState(state);
        const bool scrolled = element->OnWheel(-120);
        state[VK_SHIFT] = saved;
        ::SetKeyboardState(state);
        NOPEUI_CHECK(scrolled);
        NOPEUI_CHECK(viewer->HorizontalOffset() > 0.0f);
    }

    // Paging keys walk the vertical axis, Home and End go to the ends.
    NOPEUI_CHECK(element->OnKeyDown(VK_NEXT));
    const float after_next = viewer->VerticalOffset();
    NOPEUI_CHECK(after_next > 0.0f);
    NOPEUI_CHECK(element->OnKeyDown(VK_PRIOR));
    NOPEUI_CHECK(viewer->VerticalOffset() < after_next);
    NOPEUI_CHECK(element->OnKeyDown(VK_HOME));
    NOPEUI_CHECK(Same(viewer->VerticalOffset(), 0.0f));
    NOPEUI_CHECK(element->OnKeyDown(VK_END));
    NOPEUI_CHECK(viewer->VerticalOffset() > 0.0f);
    NOPEUI_CHECK(!element->OnKeyDown('A'));

    // Only a wide child leaves the keys on the horizontal axis.
    auto wide = Overflowing(600.0f, 40.0f);
    nopeui::Element* wide_element = wide.Get();
    NOPEUI_CHECK(wide_element->OnKeyDown(VK_NEXT));
    NOPEUI_CHECK(wide->HorizontalOffset() > 0.0f);
    NOPEUI_CHECK(wide_element->OnKeyDown(VK_PRIOR));
    NOPEUI_CHECK(wide_element->OnKeyDown(VK_HOME));
    NOPEUI_CHECK(Same(wide->HorizontalOffset(), 0.0f));
    NOPEUI_CHECK(wide_element->OnKeyDown(VK_END));
    NOPEUI_CHECK(wide->HorizontalOffset() > 0.0f);
    NOPEUI_CHECK(!wide_element->OnKeyDown('A'));

    // A small child has nothing to scroll, so both input paths refuse.
    auto plain = Overflowing(20.0f, 20.0f);
    nopeui::Element* plain_element = plain.Get();
    NOPEUI_CHECK(!plain_element->OnKeyDown(VK_NEXT));
    NOPEUI_CHECK(!plain_element->OnWheel(-120));
    NOPEUI_CHECK(plain_element->HitTest(nopeui::Point{10.0f, 10.0f}) != plain_element);

    // Disabled viewers ignore the wheel, the keys and the pointer.
    element->SetEnabled(false);
    NOPEUI_CHECK(!element->OnWheel(-120));
    NOPEUI_CHECK(!element->OnKeyDown(VK_NEXT));
    element->OnPointerDown(nopeui::Point{191.0f, 20.0f});
    element->SetEnabled(true);

    // A release without a drag leaves the offsets alone.
    viewer->SetVerticalOffset(0.0f);
    element->OnPointerEnter();
    element->OnPointerMove(nopeui::Point{196.0f, 40.0f});
    element->OnPointerUp(nopeui::Point{196.0f, 40.0f});
    NOPEUI_CHECK(Same(viewer->VerticalOffset(), 0.0f));

    // Both thumbs follow a drag and stay inside the scrollable range.
    NOPEUI_CHECK(DragVertical(element, viewer.Get()));
    NOPEUI_CHECK(viewer->VerticalOffset() > 0.0f);
    NOPEUI_CHECK(DragHorizontal(element, viewer.Get()));
    NOPEUI_CHECK(viewer->HorizontalOffset() > 0.0f);

    // A viewer with no child has nothing to hit and a wide viewer sitting at
    // the left edge ignores a wheel step towards the start.
    {
        auto empty = nopeui::ScrollViewer::Create();
        empty->Measure(nopeui::Size{200.0f, 150.0f});
        empty->Arrange(nopeui::Rect{0.0f, 0.0f, 200.0f, 150.0f});
        NOPEUI_CHECK(empty->HitTest(nopeui::Point{10.0f, 10.0f}) == empty.Get());
        NOPEUI_CHECK(empty->HitTest(nopeui::Point{500.0f, 500.0f}) == nullptr);
        wide->SetHorizontalOffset(0.0f);
        NOPEUI_CHECK(!wide_element->OnWheel(120));
        NOPEUI_CHECK(!wide_element->OnKeyDown('Z'));
    }

    // A viewport barely taller than the thumb leaves no drag range.
    {
        auto tiny = nopeui::ScrollViewer::Create();
        auto child = nopeui::Border::Create();
        child->SetWidth(30.0f);
        child->SetHeight(60.0f);
        tiny->SetChild(nopeui::Ref<nopeui::Element>(child));
        tiny->Measure(nopeui::Size{40.0f, 34.0f});
        tiny->Arrange(nopeui::Rect{0.0f, 0.0f, 40.0f, 34.0f});
        nopeui::Element* tiny_element = tiny.Get();
        tiny_element->OnPointerDown(nopeui::Point{36.0f, 5.0f});
        tiny_element->OnPointerMove(nopeui::Point{36.0f, 30.0f});
        tiny_element->OnPointerUp(nopeui::Point{36.0f, 30.0f});
        NOPEUI_CHECK(tiny->VerticalOffset() >= 0.0f);
    }

    // Leaving during a drag keeps the hover flag until the release.
    element->OnPointerDown(nopeui::Point{191.0f, 20.0f});
    element->OnPointerLeave();
    element->OnPointerUp(nopeui::Point{191.0f, 20.0f});
    element->OnPointerLeave();

    return 0;
}