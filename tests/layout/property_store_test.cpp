#include "../test_check.h"

#include <cmath>
#include <string>

#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/element.h"
#include "nopeui/layout/property_store.h"
#include "nopeui/properties/property_value.h"

namespace {

bool near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

bool FloatIs(nopeui::PropertyStore& store, std::wstring_view name, float expected) {
    nopeui::PropertyValue value;
    float number = 0.0f;
    return store.GetProperty(name, &value) && value.AsFloat(&number) &&
           near(number, expected);
}

bool IntIs(nopeui::PropertyStore& store, std::wstring_view name, int expected) {
    nopeui::PropertyValue value;
    int number = 0;
    return store.GetProperty(name, &value) && value.AsInt(&number) && number == expected;
}

nopeui::PropertyTrigger CornerRadiusTrigger() {
    nopeui::PropertyTrigger trigger;
    trigger.property = L"CornerRadius";
    trigger.value = nopeui::PropertyValue(5.0f);
    trigger.setters.emplace_back(L"Foreground", nopeui::PropertyValue(0x00999999u));
    return trigger;
}

}  // namespace

int main() {
    // A local value sits above the style value, and clearing it falls back.
    {
        auto button = nopeui::Button::Create(L"Save");
        nopeui::PropertyStore store(button.Get());

        NOPEUI_CHECK(!store.HasLocalProperty(L"CornerRadius"));
        NOPEUI_CHECK(store.ApplyStyleProperty(
            L"CornerRadius", nopeui::PropertyValue(9.0f)));
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 9.0f));

        nopeui::PropertyValue style = store.StyleOrDefault(L"CornerRadius");
        float styled = 0.0f;
        NOPEUI_CHECK(style.AsFloat(&styled) && near(styled, 9.0f));

        NOPEUI_CHECK(store.SetProperty(L"CornerRadius", nopeui::PropertyValue(5.0f)));
        NOPEUI_CHECK(store.HasLocalProperty(L"CornerRadius"));
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 5.0f));

        // A later style value cannot displace the local one.
        NOPEUI_CHECK(store.ApplyStyleProperty(
            L"CornerRadius", nopeui::PropertyValue(11.0f)));
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 5.0f));

        // Clearing the local value hands the property back to the style.
        NOPEUI_CHECK(store.ClearValue(L"CornerRadius"));
        NOPEUI_CHECK(!store.HasLocalProperty(L"CornerRadius"));
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 11.0f));

        // Dropping the style values returns the metadata default, which is the
        // button's own 4 px corner radius.
        store.ClearStyleValues();
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 4.0f));
    }

    // Triggers write above a style value and below a local one.
    {
        auto button = nopeui::Button::Create(L"Apply");
        nopeui::PropertyStore store(button.Get());

        int changes = 0;
        std::wstring last_changed;
        auto subscription = store.Subscribe(
            [&changes, &last_changed](
                const nopeui::PropertyMetadata& metadata,
                const nopeui::PropertyValue&,
                const nopeui::PropertyValue&) {
                ++changes;
                last_changed = metadata.name;
            });

        NOPEUI_CHECK(store.ApplyStyleProperty(
            L"Foreground", nopeui::PropertyValue(0x00111111u)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00111111u);
        NOPEUI_CHECK(changes == 1);
        NOPEUI_CHECK(last_changed == L"Foreground");

        int marker = 0;
        store.AddTrigger(&marker, CornerRadiusTrigger());
        // Adding a trigger twice must not double it.
        store.AddTrigger(&marker, CornerRadiusTrigger());

        NOPEUI_CHECK(store.SetProperty(L"CornerRadius", nopeui::PropertyValue(5.0f)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00999999u);

        // A local foreground outranks the trigger even while it matches.
        NOPEUI_CHECK(store.SetProperty(
            L"Foreground", nopeui::PropertyValue(0x00222222u)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00222222u);
        store.RefreshTriggers();
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00222222u);

        // Clearing the local value brings the trigger value back.
        NOPEUI_CHECK(store.ClearValue(L"Foreground"));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00999999u);

        // Leaving the trigger state restores the style value.
        NOPEUI_CHECK(store.SetProperty(L"CornerRadius", nopeui::PropertyValue(6.0f)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00111111u);

        // Re-entering the state writes the trigger value again.
        NOPEUI_CHECK(store.SetProperty(L"CornerRadius", nopeui::PropertyValue(5.0f)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00999999u);

        // Removing the trigger drops the values it wrote and keeps the local
        // corner radius the test set.
        store.RemoveTriggers(&marker);
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00111111u);
        NOPEUI_CHECK(FloatIs(store, L"CornerRadius", 5.0f));
    }

    // A style value is not written when a trigger already owns the property.
    {
        auto box = nopeui::Border::Create();
        nopeui::PropertyStore store(box.Get());

        int marker = 0;
        store.AddTrigger(&marker, CornerRadiusTrigger());
        NOPEUI_CHECK(store.SetProperty(L"CornerRadius", nopeui::PropertyValue(5.0f)));
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x00999999u);
        NOPEUI_CHECK(!store.HasLocalProperty(L"Foreground"));

        // The style arrives while the trigger owns the property: it is stored
        // but the trigger value stays visible.
        NOPEUI_CHECK(store.ApplyStyleProperty(
            L"Foreground", nopeui::PropertyValue(0x00111111u)));
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x00999999u);

        // Dropping the style values keeps the trigger value in place.
        store.ClearStyleValues();
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x00999999u);

        // With the trigger gone there is no style left, so the property falls
        // back to the metadata default instead of a stale colour. The default
        // is an explicit zero, so the element reports a foreground again.
        store.RemoveTriggers(&marker);
        NOPEUI_CHECK(box->HasForeground());
        NOPEUI_CHECK(box->ForegroundOr(0x00555555u) == 0u);
    }

    // Attached values follow the same local versus style rule.
    {
        auto box = nopeui::Border::Create();
        nopeui::PropertyStore store(box.Get());

        NOPEUI_CHECK(IntIs(store, L"Grid.Row", 0));
        NOPEUI_CHECK(store.SetAttachedValue(
            nopeui::GridRowProperty(), nopeui::PropertyValue(2), true));
        NOPEUI_CHECK(IntIs(store, L"Grid.Row", 2));
        NOPEUI_CHECK(store.HasLocalProperty(L"Grid.Row"));
        NOPEUI_CHECK(!store.SetAttachedValue(
            nopeui::GridRowProperty(), nopeui::PropertyValue(std::wstring(L"two")),
            true));

        NOPEUI_CHECK(store.ClearValue(L"Grid.Row"));
        NOPEUI_CHECK(!store.HasLocalProperty(L"Grid.Row"));
        NOPEUI_CHECK(IntIs(store, L"Grid.Row", 0));

        // A non local attached value survives ClearValue.
        NOPEUI_CHECK(store.SetAttachedValue(
            nopeui::DockProperty(), nopeui::PropertyValue(1), false));
        NOPEUI_CHECK(IntIs(store, L"Dock", 1));
        NOPEUI_CHECK(!store.HasLocalProperty(L"Dock"));
        NOPEUI_CHECK(store.ClearValue(L"Dock"));
        NOPEUI_CHECK(IntIs(store, L"Dock", 1));

        // Unknown attached names are rejected, known ones are not.
        nopeui::PropertyValue value;
        NOPEUI_CHECK(!store.GetAttachedProperty(L"Grid.Nope", &value));
    }

    // The direct setters record a local value and the element follows it.
    {
        auto button = nopeui::Button::Create(L"Direct");
        nopeui::PropertyStore store(button.Get());

        int changes = 0;
        std::wstring last_changed;
        auto subscription = store.Subscribe(
            [&changes, &last_changed](
                const nopeui::PropertyMetadata& metadata,
                const nopeui::PropertyValue&,
                const nopeui::PropertyValue&) {
                ++changes;
                last_changed = metadata.name;
            });

        NOPEUI_CHECK(store.SetProperty(L"IsEnabled", nopeui::PropertyValue(false)));
        NOPEUI_CHECK(!button->IsEnabled());
        NOPEUI_CHECK(store.HasLocalProperty(L"IsEnabled"));

        NOPEUI_CHECK(store.SetProperty(
            L"Foreground", nopeui::PropertyValue(0x00334455u)));
        NOPEUI_CHECK(button->ForegroundOr(0u) == 0x00334455u);
        NOPEUI_CHECK(changes == 1);
        NOPEUI_CHECK(last_changed == L"Foreground");

        NOPEUI_CHECK(!store.SetProperty(
            L"Foreground", nopeui::PropertyValue(std::wstring(L"blue"))));

        // Clearing both local values returns the element to its defaults.
        NOPEUI_CHECK(store.ClearValue(L"IsEnabled"));
        NOPEUI_CHECK(button->IsEnabled());
        NOPEUI_CHECK(!store.HasLocalProperty(L"IsEnabled"));
        NOPEUI_CHECK(store.ClearValue(L"Foreground"));
        // Clearing lands on the metadata default, which is an explicit zero
        // rather than "no foreground".
        NOPEUI_CHECK(button->ForegroundOr(0x00555555u) == 0u);
    }

    // Type mismatches and out of range values never reach the element.
    {
        auto box = nopeui::Border::Create();
        nopeui::PropertyStore store(box.Get());

        NOPEUI_CHECK(!store.SetProperty(
            L"Width", nopeui::PropertyValue(std::wstring(L"wide"))));
        NOPEUI_CHECK(!store.SetProperty(
            L"HorizontalAlignment", nopeui::PropertyValue(7)));
        NOPEUI_CHECK(store.SetProperty(
            L"HorizontalAlignment", nopeui::PropertyValue(2)));
        NOPEUI_CHECK(IntIs(store, L"HorizontalAlignment", 2));
        NOPEUI_CHECK(!store.SetProperty(
            L"Missing", nopeui::PropertyValue(1)));
        nopeui::PropertyValue missing;
        NOPEUI_CHECK(!store.GetProperty(L"Missing", &missing));
    }

    return 0;
}
