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
#include "nopeui/layout/control_template.h"
#include "nopeui/layout/style.h"

#include "xaml_internal.h"
#include "xaml_loader.h"

namespace nopeui {
namespace xaml {
namespace detail {

// Control templates: parsing a template block, its parts and its visual
// states, and instantiating the element tree it describes.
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

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
