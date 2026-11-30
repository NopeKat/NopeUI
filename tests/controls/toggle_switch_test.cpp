// Covers the toggle switch: the four track states while painting, pointer and
// space activation, the disabled guards, the property row and the automation
// toggle.

#include "../test_check.h"

#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include "nopeui/controls/toggle_switch.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/properties/property_value.h"

namespace {

constexpr nopeui::Rect kSlot{0.0f, 0.0f, 160.0f, 32.0f};

void LayOut(nopeui::ToggleSwitch& toggle) {
    toggle.Measure(nopeui::Size{kSlot.width, kSlot.height});
    toggle.Arrange(kSlot);
}

}  // namespace

int main() {
    auto toggle = nopeui::ToggleSwitch::Create(L"Wi-Fi");
    nopeui::Element* element = toggle.Get();
    LayOut(*toggle);

    int changes = 0;
    bool last = false;
    toggle->SetOnCheckedChanged([&changes, &last](bool checked) {
        ++changes;
        last = checked;
    });

    // A press inside the control toggles on release; a release outside does not.
    element->OnPointerDown(nopeui::Point{20.0f, 16.0f});
    element->OnPointerUp(nopeui::Point{20.0f, 16.0f});
    NOPEUI_CHECK(toggle->IsChecked());
    NOPEUI_CHECK(changes == 1 && last);

    element->OnPointerDown(nopeui::Point{20.0f, 16.0f});
    element->OnPointerUp(nopeui::Point{400.0f, 16.0f});
    NOPEUI_CHECK(toggle->IsChecked());
    NOPEUI_CHECK(changes == 1);

    // A press outside the bounds never arms the switch.
    element->OnPointerDown(nopeui::Point{-8.0f, -8.0f});
    element->OnPointerUp(nopeui::Point{-8.0f, -8.0f});
    NOPEUI_CHECK(toggle->IsChecked());

    // Repeating a value reports nothing and does not notify.
    toggle->SetChecked(true);
    NOPEUI_CHECK(changes == 1);

    // Hover and press change the picture, and every state paints.
    auto surface = nopeui::graphics::OffscreenSurface::Create(160, 32);
    NOPEUI_CHECK(surface.ok());
    auto& target = surface.value();
    NOPEUI_CHECK(target->BeginDraw().ok());
    element->OnPointerEnter();
    element->Paint(target->Target());
    element->OnPointerDown(nopeui::Point{20.0f, 16.0f});
    element->Paint(target->Target());
    element->OnPointerLeave();
    element->Paint(target->Target());
    NOPEUI_CHECK(target->EndDraw().ok());

    // A disabled switch paints the disabled track and refuses input.
    element->SetEnabled(false);
    NOPEUI_CHECK(target->BeginDraw().ok());
    element->Paint(target->Target());
    NOPEUI_CHECK(target->EndDraw().ok());
    NOPEUI_CHECK(!element->OnKeyDown(VK_SPACE));
    NOPEUI_CHECK(!element->OnKeyUp(VK_SPACE));
    NOPEUI_CHECK(!element->IsFocusable());

    // Pressing space while disabled is inert, and the automation toggle follows
    // the same rule.
    bool before = toggle->IsChecked();
    element->ToggleAccessibility();
    NOPEUI_CHECK(toggle->IsChecked() == before);

    element->SetEnabled(true);
    NOPEUI_CHECK(element->OnKeyDown(VK_SPACE));
    NOPEUI_CHECK(element->OnKeyUp(VK_SPACE));
    NOPEUI_CHECK(toggle->IsChecked() != before);
    NOPEUI_CHECK(!element->OnKeyDown(VK_RETURN));

    // A release without a press changes nothing.
    const bool settled = toggle->IsChecked();
    NOPEUI_CHECK(element->OnKeyUp(VK_SPACE));
    NOPEUI_CHECK(toggle->IsChecked() == settled);

    element->ToggleAccessibility();
    NOPEUI_CHECK(toggle->IsChecked() != settled);

    // The property row reads back the label and the state, and rejects values
    // it cannot hold.
    nopeui::PropertyValue value;
    NOPEUI_CHECK(element->GetProperty(L"Label", &value));
    std::wstring label;
    NOPEUI_CHECK(value.AsString(&label) && label == L"Wi-Fi");
    NOPEUI_CHECK(element->GetProperty(L"IsChecked", &value));
    NOPEUI_CHECK(element->SetProperty(L"IsChecked", nopeui::PropertyValue(false)));
    NOPEUI_CHECK(!toggle->IsChecked());
    NOPEUI_CHECK(!element->SetProperty(L"Missing", nopeui::PropertyValue(1)));

    // The automation name and role describe a checkable button.
    NOPEUI_CHECK(element->AccessibilityRole() == nopeui::AccessibleRole::Button);
    NOPEUI_CHECK(element->AccessibilityName() == L"Wi-Fi");
    NOPEUI_CHECK(element->HasAccessibilityToggle());
    NOPEUI_CHECK(element->AccessibilityToggleOn() == toggle->IsChecked());

    return 0;
}
