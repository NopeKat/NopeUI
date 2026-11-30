// Covers the flex panel property row, the wrap switch, grow handling and the
// paint and hit paths on an offscreen target.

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
#include "nopeui/controls/flex_panel.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/layout/attached.h"
#include "nopeui/properties/property_value.h"

namespace {

bool Same(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

nopeui::Ref<nopeui::Border> Fixed(float width, float height) {
    auto border = nopeui::Border::Create();
    border->SetWidth(width);
    border->SetHeight(height);
    return border;
}

}  // namespace

int main() {
    auto panel = nopeui::FlexPanel::Create(10.0f);
    NOPEUI_CHECK(Same(panel->Gap(), 10.0f));
    NOPEUI_CHECK(panel->GetDirection() == nopeui::FlexDirection::Row);

    // A null child is ignored.
    panel->Add(nopeui::Ref<nopeui::Element>());

    // The property row reads and writes gap, direction and wrap.
    nopeui::PropertyValue value;
    NOPEUI_CHECK(panel->GetProperty(L"Gap", &value));
    float gap = 0.0f;
    NOPEUI_CHECK(value.AsFloat(&gap) && Same(gap, 10.0f));
    NOPEUI_CHECK(panel->SetProperty(L"Gap", nopeui::PropertyValue(6.0f)));
    NOPEUI_CHECK(Same(panel->Gap(), 6.0f));
    NOPEUI_CHECK(!panel->SetProperty(L"Gap", nopeui::PropertyValue(L"wide")));

    NOPEUI_CHECK(panel->SetProperty(L"Direction", nopeui::PropertyValue(1)));
    NOPEUI_CHECK(panel->GetDirection() == nopeui::FlexDirection::Column);
    NOPEUI_CHECK(panel->SetProperty(L"Direction", nopeui::PropertyValue(0)));
    NOPEUI_CHECK(panel->GetDirection() == nopeui::FlexDirection::Row);
    NOPEUI_CHECK(!panel->SetProperty(L"Direction", nopeui::PropertyValue(L"row")));

    NOPEUI_CHECK(panel->GetProperty(L"Wrap", &value));
    NOPEUI_CHECK(panel->SetProperty(L"Wrap", nopeui::PropertyValue(true)));
    NOPEUI_CHECK(panel->Wrap());
    // Repeating the value changes nothing.
    panel->SetWrap(true);
    NOPEUI_CHECK(panel->Wrap());
    NOPEUI_CHECK(!panel->SetProperty(L"Wrap", nopeui::PropertyValue(3)));
    NOPEUI_CHECK(!panel->SetProperty(L"Missing", nopeui::PropertyValue(1)));

    // A grow child takes the leftover space next to two fixed ones.
    auto first = Fixed(40.0f, 20.0f);
    // The growing child has no width of its own so the slot decides it.
    auto grow = nopeui::Border::Create();
    grow->SetHeight(20.0f);
    grow->SetAttachedProperty(nopeui::FlexGrowProperty().name, nopeui::PropertyValue(1.0f));
    auto last = Fixed(30.0f, 20.0f);
    nopeui::Element* grow_element = grow.Get();
    nopeui::Element* last_element = last.Get();
    panel->Add(nopeui::Ref<nopeui::Element>(first));
    panel->Add(nopeui::Ref<nopeui::Element>(grow));
    panel->Add(nopeui::Ref<nopeui::Element>(last));

    panel->Measure(nopeui::Size{300.0f, 100.0f});
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 300.0f, 100.0f});
    NOPEUI_CHECK(grow_element->Bounds().width > 100.0f);
    NOPEUI_CHECK(last_element->Bounds().x > grow_element->Bounds().x);

    // With wrap on, a narrow row pushes the last child onto a second line.
    panel->SetWrap(true);
    panel->Measure(nopeui::Size{60.0f, 200.0f});
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 60.0f, 200.0f});
    NOPEUI_CHECK(last_element->Bounds().y > 0.0f);

    // Column direction places children down the panel instead.
    panel->SetWrap(false);
    panel->SetDirection(nopeui::FlexDirection::Column);
    panel->Measure(nopeui::Size{100.0f, 300.0f});
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 300.0f});
    NOPEUI_CHECK(last_element->Bounds().y > 20.0f);

    // Hit testing finds a child and a painted frame walks them.
    NOPEUI_CHECK(panel->HitTest(nopeui::Point{5.0f, 5.0f}) != panel.Get());
    auto surface = nopeui::graphics::OffscreenSurface::Create(300, 300);
    NOPEUI_CHECK(surface.ok());
    NOPEUI_CHECK(surface.value()->BeginDraw().ok());
    panel->Paint(surface.value()->Target());
    NOPEUI_CHECK(surface.value()->EndDraw().ok());

    return 0;
}
