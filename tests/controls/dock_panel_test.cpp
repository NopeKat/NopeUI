// Covers the dock panel: the four edges in order, the last child fill switch,
// a null child, hit testing from the front and a painted frame.

#include "../test_check.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <cmath>

#include "nopeui/controls/border.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/layout/attached.h"
#include "nopeui/properties/property_value.h"

namespace {

constexpr float kTolerance = 0.01f;

bool Same(float left, float right) {
    return std::abs(left - right) < kTolerance;
}

nopeui::Ref<nopeui::Border> Fixed(float width, float height, int dock) {
    auto border = nopeui::Border::Create();
    border->SetWidth(width);
    border->SetHeight(height);
    border->SetAttachedProperty(L"Dock", nopeui::PropertyValue(dock));
    return border;
}

}  // namespace

int main() {
    auto panel = nopeui::DockPanel::Create();

    // A null child is ignored instead of stored.
    panel->Add(nopeui::Ref<nopeui::Element>());

    auto top = Fixed(200.0f, 30.0f, 1);
    auto left = Fixed(60.0f, 200.0f, 0);
    auto right = Fixed(40.0f, 200.0f, 2);
    auto bottom = Fixed(200.0f, 20.0f, 3);
    // The filling child has no size of its own, so it takes the remainder.
    auto fill = nopeui::Border::Create();
    fill->SetAttachedProperty(L"Dock", nopeui::PropertyValue(0));

    nopeui::Element* top_element = top.Get();
    nopeui::Element* left_element = left.Get();
    nopeui::Element* right_element = right.Get();
    nopeui::Element* bottom_element = bottom.Get();
    nopeui::Element* fill_element = fill.Get();

    panel->Add(nopeui::Ref<nopeui::Element>(top));
    panel->Add(nopeui::Ref<nopeui::Element>(left));
    panel->Add(nopeui::Ref<nopeui::Element>(right));
    panel->Add(nopeui::Ref<nopeui::Element>(bottom));
    panel->Add(nopeui::Ref<nopeui::Element>(fill));

    panel->Measure(nopeui::Size{300.0f, 200.0f});
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 300.0f, 200.0f});

    // Each strip takes its edge and the following children see the remainder.
    NOPEUI_CHECK(Same(top_element->Bounds().y, 0.0f));
    NOPEUI_CHECK(Same(top_element->Bounds().height, 30.0f));
    NOPEUI_CHECK(Same(left_element->Bounds().x, 0.0f));
    NOPEUI_CHECK(Same(left_element->Bounds().y, 30.0f));
    NOPEUI_CHECK(Same(left_element->Bounds().width, 60.0f));
    NOPEUI_CHECK(Same(right_element->Bounds().x, 260.0f));
    NOPEUI_CHECK(Same(right_element->Bounds().width, 40.0f));
    NOPEUI_CHECK(Same(bottom_element->Bounds().y, 180.0f));
    NOPEUI_CHECK(Same(bottom_element->Bounds().height, 20.0f));
    // The last child fills what is left.
    NOPEUI_CHECK(Same(fill_element->Bounds().width, 200.0f));

    // Turning the fill off gives the last child its docked strip instead.
    NOPEUI_CHECK(panel->LastChildFill());
    panel->SetLastChildFill(false);
    NOPEUI_CHECK(!panel->LastChildFill());
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 300.0f, 200.0f});
    // Without fill the child only gets the strip its own desired size asks for,
    // so it no longer takes the remainder.
    NOPEUI_CHECK(fill_element->Bounds().width < 200.0f);
    NOPEUI_CHECK(Same(fill_element->Bounds().x, 60.0f));

    // The same switch through the property row.
    NOPEUI_CHECK(panel->SetProperty(L"LastChildFill", nopeui::PropertyValue(true)));
    NOPEUI_CHECK(panel->LastChildFill());
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 300.0f, 200.0f});
    NOPEUI_CHECK(!panel->SetProperty(L"Missing", nopeui::PropertyValue(1)));
    nopeui::PropertyValue value;
    NOPEUI_CHECK(panel->GetProperty(L"LastChildFill", &value));

    // Hit testing walks the children from the front.
    NOPEUI_CHECK(panel->HitTest(nopeui::Point{150.0f, 150.0f}) == fill_element);
    NOPEUI_CHECK(panel->HitTest(nopeui::Point{5.0f, 5.0f}) == top_element);

    // A painted frame walks every child.
    auto surface = nopeui::graphics::OffscreenSurface::Create(300, 200);
    NOPEUI_CHECK(surface.ok());
    NOPEUI_CHECK(surface.value()->BeginDraw().ok());
    panel->Paint(surface.value()->Target());
    NOPEUI_CHECK(surface.value()->EndDraw().ok());

    return 0;
}
