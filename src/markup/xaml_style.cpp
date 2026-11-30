#include "nopeui/markup/xaml.h"

#include <algorithm>
#include <cstdint>
#include <cwchar>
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

// Styles: the Style block, its setters and triggers, and applying a style to
// an element that was just built.
bool Loader::BuildStyle(const Node& node, ResourceScope* scope){
    const std::wstring target_type = LocalName(AttributeValue(node, L"TargetType"));
    if (target_type.empty()) {
        return Fail(node, "Style requires TargetType");
    }
    Ref<Style> style = Style::Create();
    const std::wstring key = AttributeValue(node, L"Key");
    if (!key.empty()) {
        style->SetTargetKey(key);
        if (scope->styles_by_key.find(key) != scope->styles_by_key.end()) {
            return Fail(node, "duplicate Style Key");
        }
    }
    style->SetTargetType(target_type);
    Ref<Element> probe = ProbeFor(target_type);
    if (!probe) {
        return Fail(node, "unknown Style TargetType");
    }
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (local == L"Setter") {
            if (!AddSetter(child, *probe, style.Get(), scope)) {
                return false;
            }
        } else if (local == L"Trigger") {
            if (!AddTrigger(child, *probe, style.Get())) {
                return false;
            }
        } else {
            return Fail(child, "Style expects Setter or Trigger elements");
        }
    }
    scope->styles->Add(style);
    if (!key.empty()) {
        scope->styles_by_key.emplace(key, std::move(style));
    }
    return true;
}

bool Loader::AddSetter(
    const Node& node,
    Element& probe,
    Style* style,
    ResourceScope* scope){
    const std::wstring property = AttributeValue(node, L"Property");
    if (property.empty()) {
        return Fail(node, "Setter requires Property");
    }
    const std::wstring raw = AttributeValue(node, L"Value");
    if (property == L"Template") {
        const std::wstring key = ResourceKey(raw);
        if (key.empty()) {
            return Fail(node, "Template Setter requires a resource key");
        }
        if (Ref<ControlTemplate> found = FindTemplate(scope, key)) {
            style->SetTemplate(std::move(found));
            return true;
        }
        return Fail(node, "Template Setter references an unknown template");
    }
    PropertyValueType type = PropertyValueType::String;
    if (!PropertyTypeFor(probe, property, &type)) {
        return Fail(node, "unknown Style property");
    }
    PropertyValue value;
    if (!ConvertPropertyValue(type, raw, &value)) {
        return Fail(node, "invalid Style value");
    }
    style->Set(property, std::move(value));
    return true;
}

bool Loader::AddTrigger(const Node& node, Element& probe, Style* style){
    const std::wstring property = AttributeValue(node, L"Property");
    const std::wstring raw = AttributeValue(node, L"Value");
    if (property.empty() || raw.empty()) {
        return Fail(node, "Trigger requires Property and Value");
    }
    PropertyValueType type = PropertyValueType::String;
    if (!PropertyTypeFor(probe, property, &type)) {
        return Fail(node, "unknown Trigger property");
    }
    PropertyTrigger trigger;
    trigger.property = property;
    if (!ConvertPropertyValue(type, raw, &trigger.value)) {
        return Fail(node, "invalid Trigger value");
    }
    if (node.children.empty()) {
        return Fail(node, "Trigger requires Setter elements");
    }
    for (const Node& child : node.children) {
        if (LocalName(child.name) != L"Setter") {
            return Fail(child, "Trigger expects Setter elements");
        }
        const std::wstring target = AttributeValue(child, L"Property");
        const std::wstring target_raw = AttributeValue(child, L"Value");
        PropertyValueType target_type = PropertyValueType::String;
        if (target.empty() || !PropertyTypeFor(probe, target, &target_type)) {
            return Fail(child, "unknown Trigger Setter property");
        }
        PropertyValue value;
        if (!ConvertPropertyValue(target_type, target_raw, &value)) {
            return Fail(child, "invalid Trigger Setter value");
        }
        trigger.setters.emplace_back(target, std::move(value));
    }
    style->AddTrigger(std::move(trigger));
    return true;
}

void Loader::ApplyStyles(Element& element){
    std::vector<ResourceScope*> chain;
    for (ResourceScope* scope = ScopeFor(element); scope != nullptr;
         scope = scope->parent) {
        chain.push_back(scope);
    }
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const auto& styles = (*it)->styles->Styles();
        for (const Ref<Style>& style : styles) {
            if (style) {
                style->Apply(element);
            }
        }
    }

    std::vector<Element*> children;
    element.CollectChildren(children);
    for (Element* child : children) {
        if (child != nullptr) {
            ApplyStyles(*child);
        }
    }
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
