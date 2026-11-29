#include "nopeui/layout/element.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>

#include <algorithm>
#include <iterator>
#include <string_view>

#include "nopeui/layout/attached.h"
#include "nopeui/theme/theme.h"

#include "element_internal.h"

namespace nopeui {

void Element::SetResource(std::wstring name, PropertyValue value) {
    for (auto& entry : resources_) {
        if (entry.first == name) {
            entry.second = std::move(value);
            return;
        }
    }
    resources_.emplace_back(std::move(name), std::move(value));
}

const PropertyValue* Element::FindLocalResource(std::wstring_view name) const noexcept {
    for (const auto& entry : resources_) {
        if (std::wstring_view(entry.first) == name) {
            return &entry.second;
        }
    }
    return nullptr;
}

bool Element::FindResourceValue(std::wstring_view name, PropertyValue* value) const noexcept {
    for (const Element* node = this; node != nullptr; node = node->parent_) {
        if (const PropertyValue* found = node->FindLocalResource(name)) {
            *value = *found;
            return true;
        }
    }
    return Colors().FindThemeResource(name, value);
}

bool Element::BindThemeResource(std::wstring property, std::wstring key) {
    PropertyValue value;
    if (FindResourceValue(key, &value)) {
        if (!SetProperty(property, value)) {
            return false;
        }
        for (const auto& entry : theme_bindings_) {
            if (entry.first == property && entry.second == key) {
                return true;
            }
        }
        theme_bindings_.emplace_back(std::move(property), std::move(key));
        return true;
    }
    // The resource may be declared later in the load, so the binding waits for
    // RefreshThemeResources() instead of failing now.
    for (const auto& entry : theme_bindings_) {
        if (entry.first == property && entry.second == key) {
            return true;
        }
    }
    theme_bindings_.emplace_back(std::move(property), std::move(key));
    return true;
}

bool Element::RefreshThemeResources() {
    bool resolved = true;
    for (const auto& entry : theme_bindings_) {
        PropertyValue value;
        if (!FindResourceValue(entry.second, &value) ||
            !SetProperty(entry.first, value)) {
            resolved = false;
        }
    }
    std::vector<Element*> children;
    CollectChildren(children);
    for (Element* child : children) {
        if (child != nullptr && !child->RefreshThemeResources()) {
            resolved = false;
        }
    }
    return resolved;
}

void Element::AddTrigger(const void* owner, const PropertyTrigger& trigger) noexcept {
    properties_.AddTrigger(owner, trigger);
}

void Element::RefreshTriggers() noexcept {
    properties_.RefreshTriggers();
}

void Element::ClearStyleValues() noexcept {
    properties_.ClearStyleValues();
}

void Element::RemoveTriggers(const void* owner) noexcept {
    properties_.RemoveTriggers(owner);
}

}  // namespace nopeui
