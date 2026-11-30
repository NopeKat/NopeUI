// Covers the event binding unit: each supported event reaches the control's
// single handler slot and reports the XAML names back through EventArgs, and
// the unsupported pairings are rejected at load time.

#include "../test_check.h"

#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/layout/element.h"
#include "nopeui/markup/xaml.h"

namespace {

struct Record {
    std::wstring event;
    std::wstring handler;
    nopeui::Element* sender = nullptr;
    bool boolean = false;
    double number = 0.0;
};

nopeui::xaml::LoadContext Recording(std::vector<Record>* records) {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [records](std::wstring_view name) {
        std::wstring handler_name(name);
        return nopeui::xaml::EventHandler(
            [records, handler_name](const nopeui::xaml::EventArgs& args) {
                records->push_back(Record{
                    std::wstring(args.event),
                    std::wstring(args.handler),
                    args.sender,
                    args.boolean,
                    args.number});
            });
    };
    return context;
}

nopeui::xaml::LoadContext Resolving() {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [](std::wstring_view) {
        return nopeui::xaml::EventHandler([](const nopeui::xaml::EventArgs&) {});
    };
    return context;
}

bool Contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

bool ExpectFailure(
    std::wstring_view source,
    std::string_view expected,
    const nopeui::xaml::LoadContext& context) {
    auto result = nopeui::xaml::Load(source, context);
    if (result.ok()) {
        std::fprintf(stderr, "expected \"%s\" but the load succeeded\n",
            std::string(expected).c_str());
        return false;
    }
    if (!Contains(result.error().message, expected)) {
        std::fprintf(stderr, "expected \"%s\" in \"%s\"\n",
            std::string(expected).c_str(), result.error().message.c_str());
        return false;
    }
    return true;
}

// A real press and release on a Button, and Enter in a TextBox, both arrive
// with the XAML attribute names and the element that owns the handler.
bool ClickAndSubmitDispatch() {
    std::vector<Record> records;
    auto result = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Button x:Name="go" Text="Go" Click="Go_Click"/>
  <TextBox x:Name="field" Submit="Field_Submit"/>
</StackPanel>
)XAML", Recording(&records));
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();

    auto* button = dynamic_cast<nopeui::Button*>(page.Find(L"go"));
    NOPEUI_CHECK(button != nullptr);
    button->Arrange(nopeui::Rect{0.0f, 0.0f, 120.0f, 40.0f});
    nopeui::Element* button_element = button;
    button_element->OnPointerDown(nopeui::Point{10.0f, 10.0f});
    button_element->OnPointerUp(nopeui::Point{10.0f, 10.0f});
    NOPEUI_CHECK(records.size() == 1);
    NOPEUI_CHECK(records[0].event == L"Click");
    NOPEUI_CHECK(records[0].handler == L"Go_Click");
    NOPEUI_CHECK(records[0].sender == button);

    // A release outside the button cancels the click.
    button_element->OnPointerDown(nopeui::Point{10.0f, 10.0f});
    button_element->OnPointerUp(nopeui::Point{500.0f, 500.0f});
    NOPEUI_CHECK(records.size() == 1);

    auto* field = dynamic_cast<nopeui::TextBox*>(page.Find(L"field"));
    NOPEUI_CHECK(field != nullptr);
    nopeui::Element* field_element = field;
    NOPEUI_CHECK(field_element->OnKeyDown(0x0D));
    NOPEUI_CHECK(records.size() == 2);
    NOPEUI_CHECK(records[1].event == L"Submit");
    NOPEUI_CHECK(records[1].handler == L"Field_Submit");
    NOPEUI_CHECK(records[1].sender == field);
    return true;
}

// CheckedChanged reports the new checked state on a check box.
bool CheckBoxReportsState() {
    std::vector<Record> records;
    auto result = nopeui::xaml::Load(LR"XAML(
<CheckBox xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml"
          x:Name="check" Label="Check" CheckedChanged="Check_Changed"/>
)XAML", Recording(&records));
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* check = dynamic_cast<nopeui::CheckBox*>(page.Find(L"check"));
    NOPEUI_CHECK(check != nullptr);

    check->SetChecked(true);
    NOPEUI_CHECK(records.size() == 1);
    NOPEUI_CHECK(records[0].event == L"CheckedChanged");
    NOPEUI_CHECK(records[0].handler == L"Check_Changed");
    NOPEUI_CHECK(records[0].sender == check);
    NOPEUI_CHECK(records[0].boolean);

    check->SetChecked(false);
    NOPEUI_CHECK(records.size() == 2);
    NOPEUI_CHECK(!records[1].boolean);
    return true;
}

// An event the element cannot raise fails the load instead of being dropped.
bool UnsupportedPairings() {
    const auto context = Resolving();
    NOPEUI_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" Submit=\"S\"/>",
        "event is not supported by this element", context));
    NOPEUI_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" ValueChanged=\"V\"/>",
        "event is not supported by this element", context));
    NOPEUI_CHECK(ExpectFailure(
        L"<CheckBox xmlns=\"https://nopeui.local/xaml\" Click=\"C\"/>",
        "event is not supported by this element", context));
    NOPEUI_CHECK(ExpectFailure(
        L"<Slider xmlns=\"https://nopeui.local/xaml\" CheckedChanged=\"C\"/>",
        "event is not supported by this element", context));
    NOPEUI_CHECK(ExpectFailure(
        L"<TextBox xmlns=\"https://nopeui.local/xaml\" Click=\"C\"/>",
        "event is not supported by this element", context));
    return true;
}

}  // namespace

int main() {
    if (!ClickAndSubmitDispatch()) {
        return 1;
    }
    if (!CheckBoxReportsState()) {
        return 1;
    }
    if (!UnsupportedPairings()) {
        return 1;
    }
    return 0;
}
