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

ResourceScope* Loader::ScopeFor(Element& element) const noexcept{
    const auto found = element_scopes_.find(&element);
    return found == element_scopes_.end() ? nullptr : found->second;
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
