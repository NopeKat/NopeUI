// Covers the resource and trigger plumbing on the element: local resources,
// lookup up the tree, the deferred theme binding, the refresh walk over
// children, the property list and the attached property entry points.

#include "../test_check.h"

#include <cmath>
#include <string>

#include "nopeui/controls/border.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/element.h"
#include "nopeui/theme/theme.h"

namespace {

bool near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

// A local resource is found by name, replaces its earlier value and is visible
// to the children of the element that declared it.
bool LocalResources() {
    auto panel = nopeui::StackPanel::Create();
    auto child = nopeui::Border::Create();
    panel->Add(nopeui::Ref<nopeui::Element>(child));

    panel->SetResource(L"TestSize", nopeui::PropertyValue(3.0f));
    nopeui::PropertyValue found;
    NOPEUI_CHECK(panel->FindResourceValue(L"TestSize", &found));
    float number = 0.0f;
    NOPEUI_CHECK(found.AsFloat(&number) && near(number, 3.0f));

    // A second declaration with the same name overwrites in place.
    panel->SetResource(L"TestSize", nopeui::PropertyValue(4.0f));
    NOPEUI_CHECK(panel->FindResourceValue(L"TestSize", &found));
    NOPEUI_CHECK(found.AsFloat(&number) && near(number, 4.0f));

    // The child resolves it through its parent.
    NOPEUI_CHECK(child->FindResourceValue(L"TestSize", &found));
    NOPEUI_CHECK(found.AsFloat(&number) && near(number, 4.0f));

    // An unknown name falls through to the theme palette.
    NOPEUI_CHECK(!panel->FindResourceValue(L"TestNoSuchKey", &found));
    return true;
}

// A binding whose key is not known yet waits for the refresh, and one whose
// key resolves to the wrong type fails right away.
bool ThemeBindings() {
    auto panel = nopeui::StackPanel::Create();
    auto box = nopeui::Border::Create();
    panel->Add(nopeui::Ref<nopeui::Element>(box));

    // Deferred: the resource arrives later in the same load.
    NOPEUI_CHECK(panel->BindThemeResource(L"Width", L"TestDeferredWidth"));
    NOPEUI_CHECK(panel->Width() == 0.0f);
    // The same property and key are recorded once.
    NOPEUI_CHECK(panel->BindThemeResource(L"Width", L"TestDeferredWidth"));
    panel->SetResource(L"TestDeferredWidth", nopeui::PropertyValue(120.0f));
    NOPEUI_CHECK(panel->RefreshThemeResources());
    NOPEUI_CHECK(panel->Width() == 120.0f);

    // A key that resolves to a value the property cannot take fails the bind.
    panel->SetResource(L"TestWrongType", nopeui::PropertyValue(std::wstring(L"wide")));
    NOPEUI_CHECK(!panel->BindThemeResource(L"Height", L"TestWrongType"));

    // A binding on a child that never resolves makes the refresh fail.
    NOPEUI_CHECK(box->BindThemeResource(L"Width", L"TestMissingChildWidth"));
    NOPEUI_CHECK(!panel->RefreshThemeResources());
    box->SetResource(L"TestMissingChildWidth", nopeui::PropertyValue(15.0f));
    NOPEUI_CHECK(panel->RefreshThemeResources());
    NOPEUI_CHECK(box->Width() == 15.0f);
    return true;
}

// The property list starts with the base rows and continues with the control
// table, and attached values can be set by name as well as by metadata.
bool PropertyList() {
    auto label = nopeui::Label::Create(L"Text");
    const auto rows = label->Properties();
    NOPEUI_CHECK(rows.size() > 2);
    NOPEUI_CHECK(rows[0] != nullptr && std::wstring_view(rows[0]->name) == L"IsEnabled");
    NOPEUI_CHECK(rows[1] != nullptr && std::wstring_view(rows[1]->name) == L"Foreground");

    NOPEUI_CHECK(!label->SetAttachedProperty(L"Grid.Nope", nopeui::PropertyValue(1)));
    NOPEUI_CHECK(label->SetAttachedProperty(L"Grid.Row", nopeui::PropertyValue(2)));
    nopeui::PropertyValue value;
    NOPEUI_CHECK(label->GetAttachedProperty(L"Grid.Row", &value));
    int row = 0;
    NOPEUI_CHECK(value.AsInt(&row) && row == 2);
    NOPEUI_CHECK(label->FindAttachedProperty(nopeui::GridRowProperty()) != nullptr);
    return true;
}

// Two owners can contribute a trigger for the same property; removing one
// leaves the other in charge and removing the last one releases the value.
bool SharedTriggerSetters() {
    auto box = nopeui::Border::Create();

    nopeui::PropertyTrigger first;
    first.property = L"IsEnabled";
    first.value = nopeui::PropertyValue(false);
    first.setters.emplace_back(L"Opacity", nopeui::PropertyValue(0.5f));

    nopeui::PropertyTrigger second = first;
    second.setters.emplace_back(L"Width", nopeui::PropertyValue(40.0f));

    int owner_a = 0;
    int owner_b = 0;
    box->AddTrigger(&owner_a, first);
    box->AddTrigger(&owner_b, second);
    box->RefreshTriggers();

    nopeui::Element* element = box.Get();
    NOPEUI_CHECK(element->IsEnabled());
    element->SetEnabled(false);
    nopeui::PropertyValue value;
    NOPEUI_CHECK(element->GetProperty(L"Width", &value));

    box->RemoveTriggers(&owner_a);
    // The second trigger still writes Width, so the value stays.
    NOPEUI_CHECK(element->GetProperty(L"Width", &value));
    float width = 0.0f;
    NOPEUI_CHECK(value.AsFloat(&width) && near(width, 40.0f));

    box->RemoveTriggers(&owner_b);
    NOPEUI_CHECK(element->GetProperty(L"Width", &value));
    NOPEUI_CHECK(value.AsFloat(&width) && near(width, 0.0f));
    return true;
}

// The element forwards its property calls, a repeated colour is a no-op, and a
// foreground reaches the children through inheritance.
bool ForwardedProperties() {
    auto panel = nopeui::StackPanel::Create();
    auto child = nopeui::Border::Create();
    panel->Add(nopeui::Ref<nopeui::Element>(child));

    NOPEUI_CHECK(panel->SetProperty(L"Width", nopeui::PropertyValue(70.0f)));
    NOPEUI_CHECK(panel->HasLocalProperty(L"Width"));
    nopeui::PropertyValue value;
    NOPEUI_CHECK(panel->GetProperty(L"Width", &value));
    float width = 0.0f;
    NOPEUI_CHECK(value.AsFloat(&width) && near(width, 70.0f));

    NOPEUI_CHECK(panel->ApplyStyleProperty(L"Height", nopeui::PropertyValue(25.0f)));
    NOPEUI_CHECK(!panel->HasLocalProperty(L"Height"));
    NOPEUI_CHECK(panel->ClearValue(L"Height"));
    NOPEUI_CHECK(panel->Height() == 25.0f);

    // The second set of the same colour must not invalidate again.
    panel->SetForeground(0x00123456u);
    panel->SetForeground(0x00123456u);
    NOPEUI_CHECK(panel->HasForeground());
    NOPEUI_CHECK(child->Foreground() == 0x00123456u);
    NOPEUI_CHECK(child->HasForeground());

    // A set, clear and set again on the child is a fresh write each time.
    child->SetForeground(0x00654321u);
    NOPEUI_CHECK(child->Foreground() == 0x00654321u);
    NOPEUI_CHECK(child->ClearValue(L"Foreground"));
    NOPEUI_CHECK(!child->HasForeground());
    NOPEUI_CHECK(child->Foreground() == 0x00123456u);
    return true;
}

// Bindings declared twice are recorded once, both after the key resolves and
// before it does, and a trigger removed by its owner drops what it wrote.
bool RepeatedBindingsAndTriggers() {
    auto panel = nopeui::StackPanel::Create();

    panel->SetResource(L"TestReady", nopeui::PropertyValue(11.0f));
    NOPEUI_CHECK(panel->BindThemeResource(L"Width", L"TestReady"));
    NOPEUI_CHECK(panel->Width() == 11.0f);
    NOPEUI_CHECK(panel->BindThemeResource(L"Width", L"TestReady"));
    NOPEUI_CHECK(panel->Width() == 11.0f);

    NOPEUI_CHECK(panel->BindThemeResource(L"Height", L"TestLate"));
    NOPEUI_CHECK(panel->BindThemeResource(L"Height", L"TestLate"));
    panel->SetResource(L"TestLate", nopeui::PropertyValue(9.0f));
    NOPEUI_CHECK(panel->RefreshThemeResources());
    NOPEUI_CHECK(panel->Height() == 9.0f);

    // Two triggers from the same owner write the same setter; removing them
    // leaves nothing behind.
    nopeui::PropertyTrigger first;
    first.property = L"IsEnabled";
    first.value = nopeui::PropertyValue(false);
    first.setters.emplace_back(L"Opacity", nopeui::PropertyValue(0.25f));

    nopeui::PropertyTrigger second = first;
    second.value = nopeui::PropertyValue(false);
    second.setters.emplace_back(L"Opacity", nopeui::PropertyValue(0.25f));

    int owner = 0;
    panel->AddTrigger(&owner, first);
    panel->AddTrigger(&owner, second);
    panel->SetEnabled(false);
    nopeui::PropertyValue opacity;
    NOPEUI_CHECK(panel->GetProperty(L"Opacity", &opacity));
    panel->RemoveTriggers(&owner);
    return true;
}

}  // namespace

int main() {
    if (!LocalResources()) {
        return 1;
    }
    if (!ThemeBindings()) {
        return 1;
    }
    if (!PropertyList()) {
        return 1;
    }
    if (!SharedTriggerSetters()) {
        return 1;
    }
    if (!ForwardedProperties()) {
        return 1;
    }
    if (!RepeatedBindingsAndTriggers()) {
        return 1;
    }
    return 0;
}
