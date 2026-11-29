#include "nopeui/markup/xaml.h"

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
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
#include "nopeui/layout/style.h"
#include "nopeui/layout/control_template.h"

#include "xaml_internal.h"
#include "xaml_loader.h"

namespace nopeui {
namespace xaml {
namespace detail {

// Element and menu construction: turning parsed nodes into control trees.

Ref<Element> Loader::BuildElement(const Node& node){
    ResourceScope* saved_scope = current_scope_;
    Ref<Element> element = BuildElementInternal(node);
    current_scope_ = saved_scope;
    return element;
}

Ref<Element> Loader::BuildElementInternal(const Node& node){
    const std::wstring local = LocalName(node.name);
    if (local.find(L'.') != std::wstring::npos) {
        Fail(node, "unsupported property element");
        return {};
    }
    Ref<Element> element = CreateControl(node);
    if (!element) {
        return {};
    }

    const Node* resource_block = nullptr;
    if (!FindResourceBlock(node, &resource_block)) {
        return {};
    }
    ResourceScope* scope = current_scope_;
    if (resource_block != nullptr) {
        scope = CreateScope(*element, *resource_block, current_scope_);
        current_scope_ = scope;
    }
    element_scopes_.emplace(element.Get(), scope);

    const std::wstring key = AttributeValue(node, L"Key");
    if (!key.empty()) {
        element->SetKey(key);
    }
    const std::wstring name = AttributeValue(node, L"Name");
    if (!name.empty()) {
        if (names_.find(name) != names_.end()) {
            Fail(node, "duplicate Name");
            return {};
        }
        names_.emplace(name, element);
    }

    if (!ApplyProperties(*element, node, false)) {
        return {};
    }
    const Attribute* tooltip = FindAttribute(node, L"ToolTip");
    if (tooltip != nullptr) {
        ToolTipService::SetToolTip(element.Get(), tooltip->value);
    }
    const Attribute* template_attribute = FindAttribute(node, L"Template");
    if (template_attribute != nullptr) {
        const std::wstring template_key = ResourceKey(template_attribute->value);
        if (template_key.empty()) {
            Fail(node, "Template requires a resource key");
            return {};
        }
        direct_templates_.push_back(
            DirectTemplate{element.Get(), &node, template_key, scope});
    }
    const Attribute* style_attribute = FindAttribute(node, L"Style");
    if (style_attribute != nullptr) {
        const std::wstring style_key = ResourceKey(style_attribute->value);
        if (style_key.empty()) {
            Fail(node, "Style requires a resource key");
            return {};
        }
        direct_styles_.push_back(
            DirectStyle{element.Get(), &node, style_key, scope});
    }

    if (local == L"ContextMenu") {
        if (!BuildMenuItems(node, *element)) {
            return {};
        }
    } else if (!AttachChildren(node, *element)) {
        return {};
    }

    const std::wstring trimmed = Trim(node.text);
    if (!trimmed.empty() && !ConsumesText(local)) {
        Fail(node, "element does not accept text content");
        return {};
    }
    locals_.push_back(LocalAttributes{element.Get(), &node});
    return element;
}

bool Loader::ConsumesText(std::wstring_view tag) const noexcept{
    return tag == L"Label" || tag == L"Button" || tag == L"CheckBox" ||
           tag == L"RadioButton" || tag == L"ToggleButton" ||
           tag == L"ToggleSwitch" || tag == L"TextBox" || tag == L"ToolTip" ||
           tag == L"ContentPresenter";
}

bool Loader::AttachChildren(const Node& node, Element& element){
    const std::wstring tag = LocalName(node.name);
    if (tag == L"MenuBar") {
        return BuildMenuBar(node, element);
    }
    std::vector<Ref<Element>> children;
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (EndsWith(local, L".Resources") || local == L"Resources") {
            continue;
        }
        if (EndsWith(local, L".ColumnDefinitions") || EndsWith(local, L".RowDefinitions")) {
            if (tag != L"Grid") {
                return Fail(child, "grid definitions require a Grid");
            }
            if (!ApplyGridDefinitions(child, element, EndsWith(local, L".ColumnDefinitions"))) {
                return false;
            }
            continue;
        }
        if (EndsWith(local, L".ContextMenu")) {
            if (child.children.size() != 1) {
                return Fail(child, "ContextMenu property expects one element");
            }
            Ref<Element> menu = BuildElement(child.children.front());
            if (!menu) {
                return false;
            }
            element.SetContextMenu(std::move(menu));
            continue;
        }
        if (EndsWith(local, L".Content")) {
            if (child.children.size() != 1) {
                return Fail(child, "Content property expects one element");
            }
            Ref<Element> content = BuildElement(child.children.front());
            if (!content) {
                return false;
            }
            children.push_back(std::move(content));
            continue;
        }
        if (local.find(L'.') != std::wstring::npos) {
            return Fail(child, "unsupported property element");
        }
        Ref<Element> child_element = BuildElement(child);
        if (!child_element) {
            return false;
        }
        children.push_back(std::move(child_element));
    }

    if (tag == L"StackPanel") {
        auto* panel = dynamic_cast<StackPanel*>(&element);
        if (panel == nullptr) {
            return Fail(node, "internal StackPanel mismatch");
        }
        for (Ref<Element>& child : children) {
            panel->Add(std::move(child));
        }
        return true;
    }
    if (tag == L"Grid") {
        auto* grid = dynamic_cast<Grid*>(&element);
        if (grid == nullptr) {
            return Fail(node, "internal Grid mismatch");
        }
        for (Ref<Element>& child : children) {
            grid->Add(std::move(child));
        }
        return true;
    }
    if (tag == L"Canvas") {
        auto* canvas = dynamic_cast<Canvas*>(&element);
        if (canvas == nullptr) {
            return Fail(node, "internal Canvas mismatch");
        }
        for (Ref<Element>& child : children) {
            canvas->Add(std::move(child));
        }
        return true;
    }
    if (tag == L"DockPanel") {
        auto* panel = dynamic_cast<DockPanel*>(&element);
        if (panel == nullptr) {
            return Fail(node, "internal DockPanel mismatch");
        }
        for (Ref<Element>& child : children) {
            panel->Add(std::move(child));
        }
        return true;
    }
    if (tag == L"FlexPanel") {
        auto* flex = dynamic_cast<FlexPanel*>(&element);
        if (flex == nullptr) {
            return Fail(node, "internal FlexPanel mismatch");
        }
        for (Ref<Element>& child : children) {
            flex->Add(std::move(child));
        }
        return true;
    }
    if (children.empty()) {
        return true;
    }
    if (tag == L"Border") {
        if (children.size() != 1) {
            return Fail(node, "Border accepts one child");
        }
        static_cast<Border*>(&element)->SetChild(std::move(children.front()));
        return true;
    }
    if (tag == L"ScrollViewer") {
        if (children.size() != 1) {
            return Fail(node, "ScrollViewer accepts one child");
        }
        static_cast<ScrollViewer*>(&element)->SetChild(std::move(children.front()));
        return true;
    }
    if (tag == L"Flyout") {
        if (children.size() != 1) {
            return Fail(node, "Flyout accepts one child");
        }
        static_cast<Flyout*>(&element)->SetContent(std::move(children.front()));
        return true;
    }
    return Fail(node, "element does not accept child elements");
}

bool Loader::ApplyGridDefinitions(const Node& node, Element& element, bool columns){
    auto* grid = dynamic_cast<Grid*>(&element);
    if (grid == nullptr) {
        return Fail(node, "internal Grid mismatch");
    }
    const std::wstring expected = columns ? L"ColumnDefinition" : L"RowDefinition";
    const std::wstring attribute_name = columns ? L"Width" : L"Height";
    for (const Node& track : node.children) {
        if (LocalName(track.name) != expected) {
            return Fail(track, "unexpected grid track element");
        }
        GridLength length = AutoLength();
        if (const Attribute* attribute = FindAttribute(track, attribute_name);
            attribute != nullptr && !ParseGridLength(attribute->value, &length)) {
            return Fail(track, "invalid grid track size");
        }
        if (columns) {
            grid->AddColumn(length);
        } else {
            grid->AddRow(length);
        }
    }
    return true;
}

Ref<Element> Loader::CreateControl(const Node& node){
    const std::wstring tag = LocalName(node.name);
    const std::wstring text = DefaultText(node);
    if (tag == L"Grid") {
        return Grid::Create();
    }
    if (tag == L"MenuBar") {
        return MenuBar::Create();
    }
    if (tag == L"Canvas") {
        return Canvas::Create();
    }
    if (tag == L"DockPanel") {
        return DockPanel::Create();
    }
    if (tag == L"FlexPanel") {
        return FlexPanel::Create();
    }
    if (tag == L"Border") {
        return Border::Create();
    }
    if (tag == L"Button") {
        return Button::Create(text);
    }
    if (tag == L"CheckBox") {
        return CheckBox::Create(text);
    }
    if (tag == L"RadioButton") {
        return RadioButton::Create(text);
    }
    if (tag == L"ToggleButton") {
        return ToggleButton::Create(text);
    }
    if (tag == L"ToggleSwitch") {
        return ToggleSwitch::Create(text);
    }
    if (tag == L"Label") {
        return Label::Create(text);
    }
    if (tag == L"TextBox") {
        return TextBox::Create(text);
    }
    if (tag == L"ToolTip") {
        return ToolTip::Create(text);
    }
    if (tag == L"StackPanel") {
        float spacing = 12.0f;
        if (const Attribute* attribute = FindAttribute(node, L"Spacing");
            attribute != nullptr && !ParseFloat(attribute->value, &spacing)) {
            Fail(node, "invalid Spacing");
            return {};
        }
        return StackPanel::Create(spacing);
    }
    if (tag == L"ProgressBar") {
        float value = 0.0f;
        if (const Attribute* attribute = FindAttribute(node, L"Value");
            attribute != nullptr && !ParseFloat(attribute->value, &value)) {
            Fail(node, "invalid ProgressBar Value");
            return {};
        }
        return ProgressBar::Create(value);
    }
    if (tag == L"Slider") {
        double value = 0.0;
        double minimum = 0.0;
        double maximum = 1.0;
        if (const Attribute* attribute = FindAttribute(node, L"Value");
            attribute != nullptr && !ParseDouble(attribute->value, &value)) {
            Fail(node, "invalid Slider Value");
            return {};
        }
        if (const Attribute* attribute = FindAttribute(node, L"Minimum");
            attribute != nullptr && !ParseDouble(attribute->value, &minimum)) {
            Fail(node, "invalid Slider Minimum");
            return {};
        }
        if (const Attribute* attribute = FindAttribute(node, L"Maximum");
            attribute != nullptr && !ParseDouble(attribute->value, &maximum)) {
            Fail(node, "invalid Slider Maximum");
            return {};
        }
        return Slider::Create(value, minimum, maximum);
    }
    if (tag == L"ScrollViewer") {
        return ScrollViewer::Create();
    }
    if (tag == L"Flyout") {
        return Flyout::Create();
    }
    if (tag == L"ContextMenu") {
        return ContextMenu::Create();
    }
    if (tag == L"ContentPresenter") {
        return ContentPresenter::Create();
    }
    if (tag == L"Image") {
        return Image::Create();
    }
    Fail(node, "unknown element");
    return {};
}

std::wstring Loader::DefaultText(const Node& node) const{
    if (const Attribute* attribute = FindAttribute(node, L"Text"); attribute != nullptr) {
        return attribute->value;
    }
    if (const Attribute* attribute = FindAttribute(node, L"Label"); attribute != nullptr) {
        return attribute->value;
    }
    return Trim(node.text);
}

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

bool Loader::BuildMenuItems(const Node& node, Element& element){
    auto* menu = dynamic_cast<ContextMenu*>(&element);
    if (menu == nullptr) {
        return Fail(node, "internal ContextMenu mismatch");
    }
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (EndsWith(local, L".Items")) {
            for (const Node& item : child.children) {
                if (!AddMenuItem(item, menu)) {
                    return false;
                }
            }
            continue;
        }
        if (!AddMenuItem(child, menu)) {
            return false;
        }
    }
    return true;
}

bool Loader::BuildMenuBar(const Node& node, Element& element){
    auto* bar = dynamic_cast<MenuBar*>(&element);
    if (bar == nullptr) {
        return Fail(node, "internal MenuBar mismatch");
    }
    for (const Node& menu_node : node.children) {
        if (LocalName(menu_node.name) != L"Menu") {
            return Fail(menu_node, "MenuBar expects Menu elements");
        }
        const std::wstring title = AttributeValue(menu_node, L"Title");
        if (title.empty()) {
            return Fail(menu_node, "Menu requires Title");
        }
        std::vector<MenuCommand> commands;
        for (const Node& item_node : menu_node.children) {
            if (LocalName(item_node.name) != L"Item") {
                return Fail(item_node, "Menu expects Item elements");
            }
            MenuCommand command;
            command.text = Trim(item_node.text);
            if (const Attribute* attribute = FindAttribute(item_node, L"Text");
                attribute != nullptr) {
                command.text = attribute->value;
            }
            if (command.text.empty()) {
                return Fail(item_node, "Menu Item requires Text");
            }
            if (const Attribute* attribute = FindAttribute(item_node, L"Click");
                attribute != nullptr) {
                if (!context_.resolve_event) {
                    return Fail(item_node, "Click requires a handler resolver");
                }
                EventHandler resolved = context_.resolve_event(attribute->value);
                if (!resolved) {
                    return Fail(item_node, "event handler was not found");
                }
                const std::wstring handler_name(attribute->value);
                command.handler = [resolved, handler_name, bar] {
                    EventArgs args;
                    args.event = L"Click";
                    args.handler = handler_name;
                    args.sender = bar;
                    resolved(args);
                };
            }
            commands.push_back(std::move(command));
        }
        bar->AddMenu(title, std::move(commands));
    }
    return true;
}

bool Loader::AddMenuItem(const Node& node, ContextMenu* menu){        if (LocalName(node.name) != L"Item") {
        return Fail(node, "ContextMenu expects Item elements");
    }
    std::wstring text = Trim(node.text);
    if (const Attribute* attribute = FindAttribute(node, L"Text"); attribute != nullptr) {
        text = attribute->value;
    }
    if (text.empty()) {
        return Fail(node, "ContextMenu Item requires Text");
    }
    std::function<void()> handler;
    if (const Attribute* attribute = FindAttribute(node, L"Click"); attribute != nullptr) {
        if (!context_.resolve_event) {
            return Fail(node, "Click requires a handler resolver");
        }
        EventHandler resolved = context_.resolve_event(attribute->value);
        if (!resolved) {
            return Fail(node, "event handler was not found");
        }
        Element* sender = menu;
        const std::wstring handler_name(attribute->value);
        handler = [resolved, sender, handler_name] {
            EventArgs args;
            args.event = L"Click";
            args.handler = handler_name;
            args.sender = sender;
            resolved(args);
        };
    }
    menu->AddItem(std::move(text), std::move(handler));
    return true;
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
