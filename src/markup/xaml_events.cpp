#include "nopeui/markup/xaml.h"

#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "nopeui/controls/button.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/toggle_switch.h"

#include "xaml_internal.h"
#include "xaml_loader.h"
namespace nopeui {
namespace xaml {
namespace detail {

// Event binding: a Click or Submit attribute becomes a handler that carries
// the resolved callback and the element that raised it.
bool Loader::BindEvent(
    Element& element,
    const Node& node,
    std::wstring_view tag,
    std::wstring_view name,
    std::wstring_view raw){
    if (!context_.resolve_event) {
        return Fail(node, "event attribute requires a handler resolver");
    }
    EventHandler handler = context_.resolve_event(std::wstring(raw));
    if (!handler) {
        return Fail(node, "event handler was not found");
    }
    Element* sender = &element;
    const std::wstring event_name(name);
    const std::wstring handler_name(raw);
    if (name == L"Click" && tag == L"Button") {
        static_cast<Button*>(&element)->SetOnClick([handler, sender, event_name, handler_name] {
            EventArgs args;
            args.event = event_name;
            args.handler = handler_name;
            args.sender = sender;
            handler(args);
        });
        return true;
    }
    if (name == L"Submit" && tag == L"TextBox") {
        static_cast<TextBox*>(&element)->SetOnSubmit(
            [handler, sender, event_name, handler_name] {
                EventArgs args;
                args.event = event_name;
                args.handler = handler_name;
                args.sender = sender;
                handler(args);
            });
        return true;
    }
    if (name == L"CheckedChanged" &&
        (tag == L"CheckBox" || tag == L"RadioButton" || tag == L"ToggleButton" ||
         tag == L"ToggleSwitch")) {
        auto bind = [handler, sender, event_name, handler_name](bool checked) {
            EventArgs args;
            args.event = event_name;
            args.handler = handler_name;
            args.sender = sender;
            args.boolean = checked;
            handler(args);
        };
        if (tag == L"CheckBox") {
            static_cast<CheckBox*>(&element)->SetOnCheckedChanged(std::move(bind));
        } else if (tag == L"RadioButton") {
            static_cast<RadioButton*>(&element)->SetOnCheckedChanged(std::move(bind));
        } else if (tag == L"ToggleButton") {
            static_cast<ToggleButton*>(&element)->SetOnCheckedChanged(std::move(bind));
        } else {
            static_cast<ToggleSwitch*>(&element)->SetOnCheckedChanged(std::move(bind));
        }
        return true;
    }
    if (name == L"ValueChanged" && tag == L"Slider") {
        static_cast<Slider*>(&element)->SetOnValueChanged(
            [handler, sender, event_name, handler_name](double value) {
                EventArgs args;
                args.event = event_name;
                args.handler = handler_name;
                args.sender = sender;
                args.number = value;
                handler(args);
            });
        return true;
    }
    return Fail(node, "event is not supported by this element");
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
