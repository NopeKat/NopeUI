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

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
