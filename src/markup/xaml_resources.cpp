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

// Resources, styles and control templates: the scope chain, key lookup and
// the objects built from a Resources block.

bool Loader::FindResourceBlock(const Node& node, const Node** block){
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (!EndsWith(local, L".Resources") && local != L"Resources") {
            continue;
        }
        if (*block != nullptr) {
            return Fail(child, "element has more than one Resources block");
        }
        *block = &child;
    }
    return true;
}

ResourceScope* Loader::CreateScope(
    Element& owner,
    const Node& block,
    ResourceScope* parent){
    scopes_.emplace_back();
    ResourceScope* scope = &scopes_.back();
    scope->owner = &owner;
    scope->block = &block;
    scope->parent = parent;
    return scope;
}

Ref<ControlTemplate> Loader::FindTemplate(
    ResourceScope* scope,
    std::wstring_view key) const{
    const std::wstring name(key);
    for (ResourceScope* current = scope; current != nullptr;
         current = current->parent) {
        if (const auto found = current->templates.find(name);
            found != current->templates.end()) {
            return found->second;
        }
    }
    return {};
}

Ref<Style> Loader::FindStyle(
    ResourceScope* scope,
    std::wstring_view key) const{
    const std::wstring name(key);
    for (ResourceScope* current = scope; current != nullptr;
         current = current->parent) {
        if (const auto found = current->styles_by_key.find(name);
            found != current->styles_by_key.end()) {
            return found->second;
        }
    }
    return {};
}

bool Loader::FindResourceValue(
    ResourceScope* scope,
    std::wstring_view key,
    PropertyValue* value) const{
    const std::wstring name(key);
    for (ResourceScope* current = scope; current != nullptr;
         current = current->parent) {
        if (const auto found = current->values.find(name);
            found != current->values.end()) {
            *value = found->second;
            return true;
        }
    }
    return false;
}

bool Loader::AddValueResource(const Node& node, ResourceScope* scope){
    const std::wstring local = LocalName(node.name);
    PropertyValueType type = PropertyValueType::String;
    if (local == L"Color") {
        type = PropertyValueType::Color;
    } else if (local == L"Number") {
        type = PropertyValueType::Float;
    } else if (local == L"Thickness") {
        type = PropertyValueType::Thickness;
    } else if (local != L"String") {
        return Fail(node, "Resources expects Style, ControlTemplate, Color, Number, Thickness or String");
    }
    const std::wstring key = AttributeValue(node, L"Key");
    if (key.empty()) {
        return Fail(node, "resource requires Key");
    }
    std::wstring raw;
    if (const Attribute* attribute = FindAttribute(node, L"Value"); attribute != nullptr) {
        raw = attribute->value;
    } else {
        raw = Trim(node.text);
    }
    if (raw.empty()) {
        return Fail(node, "resource requires a value");
    }
    PropertyValue value;
    if (!ConvertPropertyValue(type, raw, &value)) {
        return Fail(node, "invalid resource value");
    }
    scope->values[key] = value;
    if (scope->owner != nullptr) {
        scope->owner->SetResource(key, value);
    }
    return true;
}

bool Loader::AddTemplate(const Node& node, ResourceScope* scope){
    const std::wstring key = AttributeValue(node, L"Key");
    if (key.empty()) {
        return Fail(node, "ControlTemplate requires Key");
    }
    if (scope->templates.find(key) != scope->templates.end()) {
        return Fail(node, "duplicate ControlTemplate Key");
    }
    const std::wstring target_type =
        LocalName(AttributeValue(node, L"TargetType"));
    bool has_parts = false;
    bool has_visual = false;
    bool has_states = false;
    std::vector<const Node*> visual_children;
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (local == L"Part") {
            has_parts = true;
        } else if (local == L"VisualStateGroup") {
            has_states = true;
        } else {
            has_visual = true;
            visual_children.push_back(&child);
        }
    }
    if (has_parts && has_visual) {
        return Fail(node, "ControlTemplate cannot mix Part and visual content");
    }
    if (!has_parts && !has_visual) {
        return Fail(node, "ControlTemplate requires Part, visual content or VisualStateGroup");
    }
    if (has_states && has_visual) {
        return Fail(node, "visual states are only supported on Part templates");
    }
    if (has_visual && target_type.empty()) {
        return Fail(node, "visual ControlTemplate requires TargetType");
    }
    if (has_visual && visual_children.size() != 1) {
        return Fail(node, "visual ControlTemplate requires one root element");
    }

    Ref<ControlTemplate> control_template = ControlTemplate::Create();
    control_template->SetTargetType(target_type);
    if (has_parts) {
        for (const Node& child : node.children) {
            if (LocalName(child.name) == L"VisualStateGroup") {
                continue;
            }
            if (!AddPart(child, control_template.Get())) {
                return false;
            }
        }
        for (const Node& child : node.children) {
            if (LocalName(child.name) == L"VisualStateGroup" &&
                !AddVisualStates(child, control_template.Get())) {
                return false;
            }
        }
    } else {
        Ref<Element> source_probe = ProbeFor(target_type);
        if (!source_probe) {
            return Fail(node, "unknown ControlTemplate TargetType");
        }
        std::shared_ptr<Node> root_node =
            std::make_shared<Node>(*visual_children.front());
        TemplateInstance prototype =
            BuildTemplateInstance(*root_node, source_probe.Get());
        if (!prototype.root) {
            return false;
        }
        control_template->SetFactory(
            [this, root_node, source_probe] {
                return BuildTemplateInstance(*root_node, source_probe.Get());
            });
    }
    scope->templates.emplace(key, std::move(control_template));
    return true;
}

bool Loader::ParsePartAttributes(const Node& node, TemplatePart* part){
    for (const Attribute& attribute : node.attributes) {
        const std::wstring local = LocalName(attribute.name);
        if (local == L"Name" || local == L"Part" || local == L"xmlns") {
            continue;
        }
        if (local == L"Background") {
            if (!ParseColor(attribute.value, &part->background)) {
                return Fail(node, "invalid Part Background");
            }
        } else if (local == L"Foreground") {
            if (!ParseColor(attribute.value, &part->foreground)) {
                return Fail(node, "invalid Part Foreground");
            }
        } else if (local == L"Border") {
            if (!ParseColor(attribute.value, &part->border)) {
                return Fail(node, "invalid Part Border");
            }
        } else if (local == L"CornerRadius") {
            if (!ParseFloat(attribute.value, &part->corner_radius)) {
                return Fail(node, "invalid Part CornerRadius");
            }
        } else if (local == L"Padding") {
            if (!ParseThickness(attribute.value, &part->padding)) {
                return Fail(node, "invalid Part Padding");
            }
        } else {
            return Fail(node, "unknown Part attribute");
        }
    }
    return true;
}

bool Loader::AddVisualStates(const Node& node, ControlTemplate* control_template){
    const std::wstring group = AttributeValue(node, L"Name");
    if (group.empty()) {
        return Fail(node, "VisualStateGroup requires Name");
    }
    for (const Node& state : node.children) {
        if (LocalName(state.name) != L"VisualState") {
            return Fail(state, "VisualStateGroup expects VisualState elements");
        }
        const std::wstring name = AttributeValue(state, L"Name");
        if (name.empty()) {
            return Fail(state, "VisualState requires Name");
        }
        for (const Node& setter : state.children) {
            if (LocalName(setter.name) != L"StateSetter") {
                return Fail(setter, "VisualState expects StateSetter elements");
            }
            const std::wstring part = AttributeValue(setter, L"Part");
            if (part.empty()) {
                return Fail(setter, "StateSetter requires Part");
            }
            TemplatePart patch;
            if (!ParsePartAttributes(setter, &patch)) {
                return false;
            }
            control_template->SetStatePart(group, name, part, patch);
        }
    }
    return true;
}

bool Loader::AddPart(const Node& node, ControlTemplate* control_template){
    const std::wstring name = AttributeValue(node, L"Name");
    if (name.empty()) {
        return Fail(node, "Part requires Name");
    }
    TemplatePart part;
    if (!ParsePartAttributes(node, &part)) {
        return false;
    }
    control_template->SetPart(name, part);
    return true;
}

TemplateInstance Loader::BuildTemplateInstance(const Node& node, Element* source_probe){
    TemplateInstance instance;
    instance.root = BuildTemplateElement(node, &instance.bindings, source_probe);
    return instance;
}

Ref<Element> Loader::BuildTemplateElement(
    const Node& node,
    std::vector<TemplateBinding>* bindings,
    Element* source_probe){
    const std::wstring local = LocalName(node.name);
    if (local.find(L'.') != std::wstring::npos) {
        Fail(node, "unsupported property element in ControlTemplate");
        return {};
    }
    Ref<Element> element = CreateControl(node);
    if (!element) {
        return {};
    }
    if (auto* presenter = dynamic_cast<ContentPresenter*>(element.Get())) {
        const std::wstring text = DefaultText(node);
        if (!text.empty()) {
            presenter->SetText(text);
        }
    }
    if (!ApplyTemplateProperties(element, node, bindings, source_probe)) {
        return {};
    }
    if (!AttachTemplateChildren(node, *element, bindings, source_probe)) {
        return {};
    }
    const std::wstring trimmed = Trim(node.text);
    if (!trimmed.empty() && !ConsumesText(local)) {
        Fail(node, "element does not accept text content");
        return {};
    }
    return element;
}

bool Loader::ApplyTemplateProperties(
    Ref<Element>& element,
    const Node& node,
    std::vector<TemplateBinding>* bindings,
    Element* source_probe){
    const std::wstring tag = LocalName(node.name);
    for (const Attribute& attribute : node.attributes) {
        const std::wstring local = LocalName(attribute.name);
        if (attribute.name == L"xmlns" || StartsWith(attribute.name, L"xmlns:")) {
            continue;
        }
        if (IsStructuralAttribute(local)) {
            continue;
        }
        if (local == L"Style" || local == L"Template" || local == L"ToolTip" ||
            local == L"Click" || local == L"Submit" ||
            local == L"CheckedChanged" || local == L"ValueChanged") {
            return Fail(node, "attribute is not supported in ControlTemplate");
        }

        std::wstring source_property;
        if (TemplateBindingKey(attribute.value, &source_property)) {
            PropertyValueType target_type = PropertyValueType::String;
            if (!PropertyTypeFor(*element, local, &target_type)) {
                return Fail(node, "TemplateBinding target property is unknown");
            }
            if (source_probe != nullptr) {
                PropertyValueType source_type = PropertyValueType::String;
                if (!PropertyTypeFor(*source_probe, source_property, &source_type)) {
                    return Fail(node, "TemplateBinding source property is unknown");
                }
                if (source_type != target_type) {
                    return Fail(node, "TemplateBinding property types differ");
                }
            }
            TemplateBinding binding;
            binding.target = element;
            binding.target_property = local;
            binding.source_property = std::move(source_property);
            bindings->push_back(std::move(binding));
            continue;
        }

        if (!ApplyAttribute(*element, node, tag, local, attribute.value, false)) {
            return false;
        }
    }
    return true;
}

bool Loader::AttachTemplateChildren(
    const Node& node,
    Element& element,
    std::vector<TemplateBinding>* bindings,
    Element* source_probe){
    const std::wstring tag = LocalName(node.name);
    if (tag == L"ContentPresenter" && !node.children.empty()) {
        return Fail(node, "ContentPresenter does not accept child elements");
    }

    std::vector<Ref<Element>> children;
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (local.find(L'.') != std::wstring::npos) {
            return Fail(child, "property elements are not supported in ControlTemplate");
        }
        Ref<Element> child_element =
            BuildTemplateElement(child, bindings, source_probe);
        if (!child_element) {
            return false;
        }
        children.push_back(std::move(child_element));
    }
    if (children.empty()) {
        return true;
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
    if (tag == L"Border" || tag == L"ScrollViewer" || tag == L"Flyout") {
        if (children.size() != 1) {
            return Fail(node, "template container accepts one child");
        }
        if (tag == L"Border") {
            static_cast<Border*>(&element)->SetChild(std::move(children.front()));
        } else if (tag == L"ScrollViewer") {
            static_cast<ScrollViewer*>(&element)->SetChild(std::move(children.front()));
        } else {
            static_cast<Flyout*>(&element)->SetContent(std::move(children.front()));
        }
        return true;
    }
    return Fail(node, "element does not accept child elements in ControlTemplate");
}

bool Loader::BuildResourceObjects(){
    for (ResourceScope& scope : scopes_) {
        scope.styles = StyleSheet::Create();
        for (const Node& child : scope.block->children) {
            if (LocalName(child.name) != L"ControlTemplate") {
                continue;
            }
            if (!AddTemplate(child, &scope)) {
                return false;
            }
        }
        for (const Node& child : scope.block->children) {
            const std::wstring local = LocalName(child.name);
            if (local == L"ControlTemplate") {
                continue;
            }
            if (local == L"Style") {
                if (!BuildStyle(child, &scope)) {
                    return false;
                }
                continue;
            }
            if (!AddValueResource(child, &scope)) {
                return false;
            }
        }
    }
    return true;
}

Ref<Element> Loader::ProbeFor(std::wstring_view target_type){
    const std::wstring key(target_type);
    if (const auto found = probes_.find(key); found != probes_.end()) {
        return found->second;
    }
    Node probe_node;
    probe_node.name = key;
    Ref<Element> probe = CreateControl(probe_node);
    if (probe) {
        probes_.emplace(key, probe);
    }
    return probe;
}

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

ResourceScope* Loader::ScopeFor(Element& element) const noexcept{
    const auto found = element_scopes_.find(&element);
    return found == element_scopes_.end() ? nullptr : found->second;
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
