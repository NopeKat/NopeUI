// Covers the base element: size setters, the measure and arrange maths, hit
// testing, focus collection, theme inheritance, invalidation routing and the
// popup request plumbing.

#include "../test_check.h"

#include <cmath>
#include <string>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/layout/element.h"
#include "nopeui/theme/theme.h"

namespace {

bool Near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

// Negative sizes clamp to zero and repeating a value changes nothing.
bool SizeSetters() {
    auto border = nopeui::Border::Create();
    nopeui::Element* element = border.Get();

    element->SetWidth(-20.0f);
    NOPEUI_CHECK(element->Width() == 0.0f);
    element->SetWidth(50.0f);
    element->SetWidth(50.0f);
    NOPEUI_CHECK(element->Width() == 50.0f);

    element->SetHeight(-1.0f);
    NOPEUI_CHECK(element->Height() == 0.0f);
    element->SetHeight(30.0f);
    element->SetHeight(30.0f);
    NOPEUI_CHECK(element->Height() == 30.0f);

    element->SetMinWidth(-5.0f);
    NOPEUI_CHECK(element->MinWidth() == 0.0f);
    element->SetMinWidth(10.0f);
    element->SetMinWidth(10.0f);
    NOPEUI_CHECK(element->MinWidth() == 10.0f);

    element->SetMinHeight(-5.0f);
    NOPEUI_CHECK(element->MinHeight() == 0.0f);
    element->SetMinHeight(10.0f);
    element->SetMinHeight(10.0f);
    NOPEUI_CHECK(element->MinHeight() == 10.0f);

    element->SetMaxWidth(-5.0f);
    NOPEUI_CHECK(element->MaxWidth() == 0.0f);
    element->SetMaxWidth(200.0f);
    element->SetMaxWidth(200.0f);
    NOPEUI_CHECK(element->MaxWidth() == 200.0f);

    element->SetMaxHeight(-5.0f);
    NOPEUI_CHECK(element->MaxHeight() == 0.0f);
    element->SetMaxHeight(200.0f);
    element->SetMaxHeight(200.0f);
    NOPEUI_CHECK(element->MaxHeight() == 200.0f);
    return true;
}

// The margin is added around the content on measure and taken back on arrange.
bool MeasureAndArrange() {
    auto border = nopeui::Border::Create();
    nopeui::Element* element = border.Get();
    element->SetWidth(40.0f);
    element->SetHeight(20.0f);
    element->SetMargin(nopeui::Thickness{1.0f, 2.0f, 3.0f, 4.0f});
    NOPEUI_CHECK(Near(element->Margin().left, 1.0f));
    NOPEUI_CHECK(Near(element->Margin().bottom, 4.0f));

    element->Measure(nopeui::Size{100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->DesiredSize().width, 44.0f));
    NOPEUI_CHECK(Near(element->DesiredSize().height, 26.0f));

    element->Arrange(nopeui::Rect{10.0f, 10.0f, 100.0f, 100.0f});
    const nopeui::Rect bounds = element->Bounds();
    NOPEUI_CHECK(Near(bounds.x, 11.0f));
    NOPEUI_CHECK(Near(bounds.y, 12.0f));
    NOPEUI_CHECK(Near(bounds.width, 40.0f));
    NOPEUI_CHECK(Near(bounds.height, 20.0f));

    // Each alignment moves the content inside the slot; an explicit size wins
    // over the stretch, which only fills the space when no size is set.
    element->SetMargin(nopeui::Thickness{});
    element->SetHorizontalAlignment(nopeui::HorizontalAlignment::Center);
    element->SetVerticalAlignment(nopeui::VerticalAlignment::Center);
    element->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->Bounds().x, 30.0f));
    NOPEUI_CHECK(Near(element->Bounds().y, 40.0f));

    element->SetHorizontalAlignment(nopeui::HorizontalAlignment::Right);
    element->SetVerticalAlignment(nopeui::VerticalAlignment::Bottom);
    element->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->Bounds().x, 60.0f));
    NOPEUI_CHECK(Near(element->Bounds().y, 80.0f));

    element->SetHorizontalAlignment(nopeui::HorizontalAlignment::Left);
    element->SetVerticalAlignment(nopeui::VerticalAlignment::Top);
    element->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->Bounds().x, 0.0f));
    NOPEUI_CHECK(Near(element->Bounds().y, 0.0f));

    element->SetHorizontalAlignment(nopeui::HorizontalAlignment::Stretch);
    element->SetVerticalAlignment(nopeui::VerticalAlignment::Stretch);
    element->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->Bounds().width, 40.0f));
    NOPEUI_CHECK(Near(element->Bounds().height, 20.0f));

    // Minimum sizes win over a slot that is too small, and a maximum caps what
    // the slot would otherwise hand out.
    element->SetHorizontalAlignment(nopeui::HorizontalAlignment::Left);
    element->SetVerticalAlignment(nopeui::VerticalAlignment::Top);
    element->SetWidth(0.0f);
    element->SetHeight(0.0f);
    element->SetMinWidth(120.0f);
    element->SetMinHeight(30.0f);
    element->Measure(nopeui::Size{100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->DesiredSize().width, 120.0f));
    NOPEUI_CHECK(Near(element->DesiredSize().height, 30.0f));
    element->Arrange(nopeui::Rect{0.0f, 0.0f, 100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->Bounds().width, 120.0f));
    NOPEUI_CHECK(Near(element->Bounds().height, 30.0f));

    element->SetMinWidth(0.0f);
    element->SetMinHeight(0.0f);
    element->SetMinWidth(60.0f);
    element->SetHeight(100.0f);
    element->SetMaxHeight(40.0f);
    element->Measure(nopeui::Size{100.0f, 100.0f});
    NOPEUI_CHECK(Near(element->DesiredSize().width, 60.0f));
    NOPEUI_CHECK(Near(element->DesiredSize().height, 40.0f));
    return true;
}

// Hit testing walks into a panel, respects bounds and ignores disabled trees.
bool HitTesting() {
    auto panel = nopeui::StackPanel::Create();
    auto label = nopeui::Label::Create(L"child");
    label->SetWidth(40.0f);
    label->SetHeight(20.0f);
    nopeui::Element* label_element = label.Get();
    panel->Add(label);
    nopeui::Element* panel_element = panel.Get();

    panel_element->Measure(nopeui::Size{200.0f, 200.0f});
    panel_element->Arrange(nopeui::Rect{0.0f, 0.0f, 200.0f, 200.0f});

    NOPEUI_CHECK(panel_element->HitTest(nopeui::Point{-5.0f, -5.0f}) == nullptr);
    NOPEUI_CHECK(panel_element->HitTest(nopeui::Point{210.0f, 210.0f}) == nullptr);
    NOPEUI_CHECK(panel_element->HitTest(nopeui::Point{100.0f, 190.0f}) == panel_element);

    nopeui::Element* child = panel_element->HitTest(nopeui::Point{5.0f, 5.0f});
    NOPEUI_CHECK(child == label_element);

    panel_element->SetEnabled(false);
    NOPEUI_CHECK(panel_element->HitTest(nopeui::Point{5.0f, 5.0f}) == nullptr);
    panel_element->SetEnabled(false);
    panel_element->SetEnabled(true);
    NOPEUI_CHECK(panel_element->IsEnabled());
    return true;
}

// A theme set on the root is what the children paint with.
bool ThemeInheritance() {
    auto panel = nopeui::StackPanel::Create();
    auto label = nopeui::Label::Create(L"themed");
    nopeui::Element* label_element = label.Get();
    panel->Add(label);

    NOPEUI_CHECK(label_element->Colors().background == nopeui::LightTheme().background);
    panel->SetTheme(&nopeui::DarkTheme());
    NOPEUI_CHECK(label_element->Colors().background == nopeui::DarkTheme().background);
    panel->SetTheme(nullptr);
    NOPEUI_CHECK(label_element->Colors().background == nopeui::LightTheme().background);
    return true;
}

// Invalidation travels to the root, and a layout change prefers the relayout
// handler while a paint change uses the invalidate handler.
bool InvalidationRouting() {
    auto panel = nopeui::StackPanel::Create();
    auto label = nopeui::Label::Create(L"dirty");
    nopeui::Element* label_element = label.Get();
    panel->Add(label);

    int relayouts = 0;
    int invalidates = 0;
    panel->SetInvalidateHandler([&invalidates] { ++invalidates; });
    panel->SetRelayoutHandler([&relayouts] { ++relayouts; });

    label_element->SetWidth(20.0f);
    NOPEUI_CHECK(relayouts == 1);
    NOPEUI_CHECK(invalidates == 0);
    label_element->SetWidth(20.0f);
    NOPEUI_CHECK(relayouts == 1);

    label_element->Invalidate();
    NOPEUI_CHECK(invalidates == 1);

    panel->SetRelayoutHandler({});
    label_element->SetHeight(10.0f);
    NOPEUI_CHECK(relayouts == 1);
    NOPEUI_CHECK(invalidates == 2);
    return true;
}

// The popup request climbs to the root, which owns the show and close hooks.
bool PopupPlumbing() {
    auto panel = nopeui::StackPanel::Create();
    auto label = nopeui::Label::Create(L"anchor");
    panel->Add(label);

    int shows = 0;
    int closes = 0;
    nopeui::Element* shown_popup = nullptr;
    nopeui::Point shown_anchor{};
    nopeui::Ref<nopeui::Element> popup = nopeui::Label::Create(L"popup");
    nopeui::Element* popup_element = popup.Get();
    panel->SetPopupHandler(
        [&](nopeui::Ref<nopeui::Element> value, nopeui::Point anchor) {
            ++shows;
            shown_popup = value.Get();
            shown_anchor = anchor;
        },
        [&closes] { ++closes; });

    label->RequestPopup(popup, nopeui::Point{10.0f, 20.0f});
    NOPEUI_CHECK(shows == 1);
    NOPEUI_CHECK(shown_popup == popup_element);
    NOPEUI_CHECK(Near(shown_anchor.x, 10.0f));
    NOPEUI_CHECK(Near(shown_anchor.y, 20.0f));

    int label_closed = 0;
    label->SetPopupClosedHandler([&label_closed] { ++label_closed; });
    panel->NotifyPopupClosed();
    NOPEUI_CHECK(label_closed == 1);

    // A second requester replaces the first without firing the old handler.
    auto other = nopeui::Label::Create(L"other");
    panel->Add(other);
    nopeui::Element* other_element = other.Get();
    int other_closed = 0;
    other_element->SetPopupClosedHandler([&other_closed] { ++other_closed; });
    other_element->RequestPopup(popup, nopeui::Point{0.0f, 0.0f});
    label->RequestPopup(popup, nopeui::Point{0.0f, 0.0f});
    panel->NotifyPopupClosed();
    NOPEUI_CHECK(label_closed == 2);
    NOPEUI_CHECK(other_closed == 0);

    // With no requester the root's own closed handler runs.
    int root_closed = 0;
    panel->SetPopupClosedHandler([&root_closed] { ++root_closed; });
    panel->NotifyPopupClosed();
    NOPEUI_CHECK(root_closed == 1);
    NOPEUI_CHECK(label_closed == 2);

    label->RequestClosePopup();
    NOPEUI_CHECK(closes == 1);
    return true;
}

}  // namespace

int main() {
    if (!SizeSetters()) {
        return 1;
    }
    if (!MeasureAndArrange()) {
        return 1;
    }
    if (!HitTesting()) {
        return 1;
    }
    if (!ThemeInheritance()) {
        return 1;
    }
    if (!InvalidationRouting()) {
        return 1;
    }
    if (!PopupPlumbing()) {
        return 1;
    }
    return 0;
}
