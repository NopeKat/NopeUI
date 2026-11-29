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
    for (const TriggerEntry& entry : triggers_) {
        if (entry.owner == owner && entry.trigger.property == trigger.property &&
            entry.trigger.value.Equals(trigger.value)) {
            return;
        }
    }
    triggers_.push_back(TriggerEntry{owner, trigger});

    const std::wstring watched = trigger.property;
    if (trigger_subscriptions_.find(watched) != trigger_subscriptions_.end()) {
        return;
    }
    auto subscription = SubscribePropertyChanged(
        [this, watched](
            const PropertyMetadata& metadata,
            const PropertyValue&,
            const PropertyValue&) {
            if (std::wstring_view(metadata.name) == watched) {
                EvaluateTriggeredProperty(watched);
            }
        });
    trigger_subscriptions_.emplace(watched, std::move(subscription));
}

void Element::RefreshTriggers() noexcept {
    std::vector<std::wstring> watched;
    for (const TriggerEntry& entry : triggers_) {
        bool known = false;
        for (const std::wstring& name : watched) {
            if (name == entry.trigger.property) {
                known = true;
                break;
            }
        }
        if (!known) {
            watched.push_back(entry.trigger.property);
        }
    }
    for (const std::wstring& name : watched) {
        EvaluateTriggeredProperty(name);
    }
}

void Element::EvaluateTriggeredProperty(std::wstring_view name) noexcept {
    if (evaluating_trigger_) {
        return;
    }
    evaluating_trigger_ = true;
    for (const TriggerEntry& entry : triggers_) {
        if (std::wstring_view(entry.trigger.property) != name) {
            continue;
        }
        PropertyValue current;
        const bool match =
            GetProperty(name, &current) && current.Equals(entry.trigger.value);
        for (const auto& setter : entry.trigger.setters) {
            if (HasLocalProperty(setter.first)) {
                continue;
            }
            if (match) {
                SetTriggerValue(setter.first, setter.second);
            } else {
                ClearTriggerValue(setter.first);
            }
        }
    }
    evaluating_trigger_ = false;
}

void Element::SetTriggerValue(std::wstring_view name, const PropertyValue& value) noexcept {
    if (HasLocalProperty(name)) {
        return;
    }
    const std::wstring key(name);
    const auto found = trigger_values_.find(key);
    if (found != trigger_values_.end() && found->second.Equals(value)) {
        return;
    }
    trigger_values_[key] = value;
    SetPropertyCore(name, value, false);
}

void Element::ClearTriggerValue(std::wstring_view name) noexcept {
    auto found = trigger_values_.find(std::wstring(name));
    if (found == trigger_values_.end()) {
        return;
    }
    trigger_values_.erase(found);
    SetPropertyCore(name, StyleOrDefault(name), false);
}

void Element::ClearStyleValues() noexcept {
    std::vector<std::wstring> names;
    names.reserve(style_values_.size());
    for (const auto& entry : style_values_) {
        names.push_back(entry.first);
    }
    style_values_.clear();
    for (const std::wstring& name : names) {
        if (HasLocalProperty(name) || trigger_values_.count(name) != 0) {
            continue;
        }
        SetPropertyCore(name, StyleOrDefault(name), false);
    }
}

void Element::RemoveTriggers(const void* owner) noexcept {
    std::vector<std::wstring> affected;
    for (auto it = triggers_.begin(); it != triggers_.end();) {
        if (it->owner != owner) {
            ++it;
            continue;
        }
        for (const auto& setter : it->trigger.setters) {
            bool known = false;
            for (const std::wstring& name : affected) {
                if (name == setter.first) {
                    known = true;
                    break;
                }
            }
            if (!known) {
                affected.push_back(setter.first);
            }
        }
        it = triggers_.erase(it);
    }
    for (const std::wstring& name : affected) {
        bool stillWritten = false;
        for (const TriggerEntry& entry : triggers_) {
            for (const auto& setter : entry.trigger.setters) {
                if (setter.first == name) {
                    stillWritten = true;
                    break;
                }
            }
            if (stillWritten) {
                break;
            }
        }
        if (stillWritten) {
            EvaluateTriggeredProperty(name);
        } else {
            ClearTriggerValue(name);
        }
    }
}

}  // namespace nopeui
