#include "nopeui/markup/xaml.h"

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/base/strings.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/content_presenter.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/flyout.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/image.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/toggle_switch.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/control_template.h"
#include "nopeui/layout/style.h"

#include "xaml_internal.h"
#include "xaml_loader.h"

namespace nopeui {
namespace xaml {
namespace detail {

// Property and event binding: attributes on a node become element state.
bool Loader::ApplyProperties(Element& element, const Node& node, bool local_only){
    const std::wstring tag = LocalName(node.name);
    for (const Attribute& attribute : node.attributes) {
        const std::wstring local = LocalName(attribute.name);
        if (attribute.name == L"xmlns" || StartsWith(attribute.name, L"xmlns:")) {
            continue;
        }
        if (IsStructuralAttribute(local) || local == L"Style" || local == L"Template" ||
            local == L"ToolTip") {
            continue;
        }
        if (local_only && (local == L"Click" || local == L"Submit" ||
                           local == L"CheckedChanged" || local == L"ValueChanged")) {
            continue;
        }
        if (!ApplyAttribute(element, node, tag, local, attribute.value, local_only)) {
            return false;
        }
    }
    return true;
}

bool Loader::ApplyAttribute(
    Element& element,
    const Node& node,
    std::wstring_view tag,
    std::wstring_view name,
    std::wstring_view raw,
    bool local_only){
    if (name == L"xmlns" || StartsWith(name, L"xmlns")) {
        return true;
    }
    if (local_only && (name == L"Click" || name == L"Submit" ||
                       name == L"CheckedChanged" || name == L"ValueChanged")) {
        return true;
    }
    if (name == L"Click" || name == L"Submit" || name == L"CheckedChanged" ||
        name == L"ValueChanged") {
        return BindEvent(element, node, tag, name, raw);
    }
    if (ReadOnlyTextProperty(tag, name)) {
        return true;
    }
    std::wstring theme_key;
    if (ThemeResourceKey(raw, &theme_key)) {
        PropertyValueType type = PropertyValueType::String;
        if (!PropertyTypeFor(element, name, &type)) {
            return Fail(node, "unknown property");
        }
        // The binding resolves in-scope values now and waits for the theme
        // refresh when the key is declared later in the same load.
        if (!element.BindThemeResource(std::wstring(name), std::move(theme_key))) {
            return Fail(node, "ThemeResource value does not match the property");
        }
        return true;
    }
    if (name == L"Dock") {
        const std::wstring value = Trim(raw);
        int side = 0;
        if (value == L"Left") {
            side = 0;
        } else if (value == L"Top") {
            side = 1;
        } else if (value == L"Right") {
            side = 2;
        } else if (value == L"Bottom") {
            side = 3;
        } else {
            return Fail(node, "invalid Dock value");
        }
        if (!element.SetAttachedProperty(DockProperty(), PropertyValue(side))) {
            return Fail(node, "Dock rejected the value");
        }
        return true;
    }
    if (name == L"Direction" && tag == L"FlexPanel") {
        const std::wstring value = Trim(raw);
        int direction = 0;
        if (value == L"Row") {
            direction = 0;
        } else if (value == L"Column") {
            direction = 1;
        } else if (!ParseInt(raw, &direction)) {
            return Fail(node, "invalid Direction value");
        }
        if (!element.SetProperty(L"Direction", PropertyValue(direction))) {
            return Fail(node, "FlexPanel rejected Direction");
        }
        return true;
    }
    if (IsAttachedPropertyName(name)) {
        const AttachedPropertyMetadata* metadata = FindAttachedProperty(name);
        PropertyValue attached;
        if (!ConvertPropertyValue(metadata->type, raw, &attached)) {
            return Fail(node, "invalid attached property value");
        }
        if (!element.SetAttachedProperty(*metadata, attached)) {
            return Fail(node, "attached property rejected the value");
        }
        return true;
    }
    if (name == L"Padding" && tag == L"Border") {
        Thickness padding;
        if (!ParseThickness(raw, &padding)) {
            return Fail(node, "invalid Padding");
        }
        static_cast<Border*>(&element)->SetPadding(padding);
        return true;
    }
    if (name == L"Source" && tag == L"Image") {
        Result<std::string> utf8 = Utf16ToUtf8(ToUtf16(raw));
        if (!utf8.ok()) {
            return Fail(node, "invalid image path");
        }
        if (!static_cast<Image*>(&element)->LoadFromFile(utf8.value())) {
            return Fail(node, "image failed to load");
        }
        return true;
    }
    if (name == L"Stretch" && tag == L"Image") {
        const std::wstring value = Trim(raw);
        ImageStretch stretch = ImageStretch::Uniform;
        if (value == L"None") {
            stretch = ImageStretch::None;
        } else if (value == L"Fill") {
            stretch = ImageStretch::Fill;
        } else if (value == L"Uniform") {
            stretch = ImageStretch::Uniform;
        } else if (value == L"UniformToFill") {
            stretch = ImageStretch::UniformToFill;
        } else {
            return Fail(node, "invalid Stretch");
        }
        static_cast<Image*>(&element)->SetStretch(stretch);
        return true;
    }
    if (name == L"Orientation" && tag == L"StackPanel") {
        const std::wstring value = Trim(raw);
        if (value == L"Vertical") {
            static_cast<StackPanel*>(&element)->SetOrientation(Orientation::Vertical);
            return true;
        }
        if (value == L"Horizontal") {
            static_cast<StackPanel*>(&element)->SetOrientation(Orientation::Horizontal);
            return true;
        }
        return Fail(node, "invalid Orientation");
    }
    PropertyValueType type = PropertyValueType::String;
    if (!PropertyTypeFor(element, name, &type)) {
        return Fail(node, "unknown property");
    }
    PropertyValue value;
    if (!ConvertPropertyValue(type, raw, &value)) {
        return Fail(node, "invalid property value");
    }
    if (!element.SetProperty(name, value)) {
        return Fail(node, "property rejected the value");
    }
    return true;
}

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
