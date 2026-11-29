#include "nopeui/layout/property_store.h"

#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/layout/attached.h"
#include "nopeui/layout/element.h"

#include "element_internal.h"

namespace nopeui {

bool PropertyStore::GetProperty(std::wstring_view name, PropertyValue* value) const noexcept {
    if (name == L"IsEnabled") {
        *value = PropertyValue(owner_->enabled_);
        return true;
    }
    if (name == L"Foreground") {
        *value = PropertyValue(owner_->Foreground());
        return true;
    }
    if (name == L"Margin") {
        *value = PropertyValue(owner_->margin_);
        return true;
    }
    if (name == L"Width") {
        *value = PropertyValue(owner_->width_);
        return true;
    }
    if (name == L"Height") {
        *value = PropertyValue(owner_->height_);
        return true;
    }
    if (name == L"MinWidth") {
        *value = PropertyValue(owner_->min_width_);
        return true;
    }
    if (name == L"MinHeight") {
        *value = PropertyValue(owner_->min_height_);
        return true;
    }
    if (name == L"MaxWidth") {
        *value = PropertyValue(owner_->max_width_);
        return true;
    }
    if (name == L"MaxHeight") {
        *value = PropertyValue(owner_->max_height_);
        return true;
    }
    if (name == L"HorizontalAlignment") {
        *value = PropertyValue(static_cast<int>(owner_->horizontal_alignment_));
        return true;
    }
    if (name == L"VerticalAlignment") {
        *value = PropertyValue(static_cast<int>(owner_->vertical_alignment_));
        return true;
    }
    if (IsAttachedPropertyName(name)) {
        return GetAttachedProperty(name, value);
    }

    std::size_t count = 0;
    const PropertyMetadata* table = owner_->ControlPropertyTable(&count);
    const PropertyMetadata* metadata = FindMetadata(table, count, name);
    if (metadata == nullptr) {
        return false;
    }
    if (owner_->GetControlProperty(name, value)) {
        return true;
    }
    *value = metadata->default_value;
    return true;
}

bool PropertyStore::SetProperty(std::wstring_view name, const PropertyValue& value) noexcept {
    return SetPropertyCore(name, value, true);
}

bool PropertyStore::ApplyStyleProperty(
    std::wstring_view name, const PropertyValue& value) noexcept {
    style_values_[std::wstring(name)] = value;
    if (HasLocalProperty(name)) {
        return true;
    }
    if (trigger_values_.find(std::wstring(name)) != trigger_values_.end()) {
        // A matching trigger keeps the property until it stops matching.
        return true;
    }
    return SetPropertyCore(name, value, false);
}

bool PropertyStore::ClearValue(std::wstring_view name) noexcept {
    PropertyValue probe;
    if (!GetProperty(name, &probe)) {
        return false;
    }
    bool removed = false;
    for (auto it = local_properties_.begin(); it != local_properties_.end(); ++it) {
        if (std::wstring_view(*it) == name) {
            local_properties_.erase(it);
            removed = true;
            break;
        }
    }
    if (const AttachedPropertyMetadata* metadata = nopeui::FindAttachedProperty(name)) {
        for (auto it = attached_.begin(); it != attached_.end(); ++it) {
            if (it->metadata == metadata && it->local) {
                attached_.erase(it);
                removed = true;
                break;
            }
        }
    }
    if (!removed) {
        return true;
    }
    const auto active = trigger_values_.find(std::wstring(name));
    if (active != trigger_values_.end()) {
        SetPropertyCore(name, active->second, false);
    } else {
        ResetToFallback(name);
        // A trigger that lost to the local value gets another chance.
        RefreshTriggers();
    }
    return true;
}

void PropertyStore::ResetToFallback(std::wstring_view name) noexcept {
    // A style value is a real value, even when it equals the default.
    if (const auto found = style_values_.find(std::wstring(name));
        found != style_values_.end()) {
        SetPropertyCore(name, found->second, false);
        return;
    }
    // Foreground has no default: an element without one inherits from its
    // parent, so writing the metadata default would pin it to black instead.
    if (name == L"Foreground") {
        if (!owner_->has_foreground_) {
            return;
        }
        const std::uint32_t previous = owner_->foreground_;
        owner_->has_foreground_ = false;
        owner_->foreground_ = 0;
        owner_->Invalidate();
        changed_.Raise(
            kForegroundProperty, PropertyValue(previous), PropertyValue(0u));
        return;
    }
    SetPropertyCore(name, StyleOrDefault(name), false);
}

bool PropertyStore::HasLocalProperty(std::wstring_view name) const noexcept {
    for (const std::wstring& local : local_properties_) {
        if (std::wstring_view(local) == name) {
            return true;
        }
    }
    return false;
}

void PropertyStore::RecordLocalProperty(std::wstring_view name) noexcept {
    if (HasLocalProperty(name)) {
        return;
    }
    local_properties_.emplace_back(name);
}

PropertyValue PropertyStore::StyleOrDefault(std::wstring_view name) const noexcept {
    const auto found = style_values_.find(std::wstring(name));
    if (found != style_values_.end()) {
        return found->second;
    }
    if (const PropertyMetadata* metadata = FindBaseMetadata(name)) {
        return metadata->default_value;
    }
    if (const AttachedPropertyMetadata* attached = nopeui::FindAttachedProperty(name)) {
        return attached->default_value;
    }
    std::size_t count = 0;
    const PropertyMetadata* table = owner_->ControlPropertyTable(&count);
    if (const PropertyMetadata* metadata = FindMetadata(table, count, name)) {
        return metadata->default_value;
    }
    return PropertyValue();
}

void PropertyStore::RaiseControlPropertyChange(
    std::wstring_view name,
    const PropertyValue& previous,
    const PropertyValue& value) noexcept {
    std::size_t count = 0;
    const PropertyMetadata* table = owner_->ControlPropertyTable(&count);
    for (std::size_t index = 0; index < count; ++index) {
        if (name == table[index].name) {
            changed_.Raise(table[index], previous, value);
            return;
        }
    }
}

bool PropertyStore::SetPropertyCore(
    std::wstring_view name,
    const PropertyValue& value,
    bool local) noexcept {
    if (name == L"IsEnabled") {
        bool enabled = true;
        if (!value.AsBool(&enabled)) {
            return false;
        }
        owner_->SetEnabled(enabled);
        if (local) {
            RecordLocalProperty(name);
        }
        return true;
    }
    if (name == L"Foreground") {
        std::uint32_t color = 0;
        if (!value.AsColor(&color)) {
            return false;
        }
        const bool was_set = owner_->has_foreground_;
        const std::uint32_t old = owner_->foreground_;
        owner_->SetForeground(color);
        if (local) {
            RecordLocalProperty(name);
        }
        if (!was_set || old != owner_->foreground_) {
            changed_.Raise(
                kForegroundProperty,
                PropertyValue(was_set ? old : 0),
                PropertyValue(owner_->foreground_));
        }
        return true;
    }

    if (const PropertyMetadata* metadata = FindBaseMetadata(name);
        metadata != nullptr && metadata != &kIsEnabledProperty &&
        metadata != &kForegroundProperty) {
        if (!TypeMatches(metadata->type, value)) {
            return false;
        }
        PropertyValue previous = metadata->default_value;
        GetProperty(name, &previous);
        if (name == L"Margin") {
            Thickness margin;
            if (!value.AsThickness(&margin)) {
                return false;
            }
            owner_->SetMargin(margin);
        } else if (name == L"Width" || name == L"Height" || name == L"MinWidth" ||
                   name == L"MinHeight" || name == L"MaxWidth" || name == L"MaxHeight") {
            float number = 0.0f;
            if (!value.AsFloat(&number)) {
                return false;
            }
            if (name == L"Width") {
                owner_->SetWidth(number);
            } else if (name == L"Height") {
                owner_->SetHeight(number);
            } else if (name == L"MinWidth") {
                owner_->SetMinWidth(number);
            } else if (name == L"MinHeight") {
                owner_->SetMinHeight(number);
            } else if (name == L"MaxWidth") {
                owner_->SetMaxWidth(number);
            } else {
                owner_->SetMaxHeight(number);
            }
        } else {
            int alignment = 0;
            if (!value.AsInt(&alignment) || alignment < 0 || alignment > 3) {
                return false;
            }
            if (name == L"HorizontalAlignment") {
                owner_->SetHorizontalAlignment(static_cast<HorizontalAlignment>(alignment));
            } else {
                owner_->SetVerticalAlignment(static_cast<VerticalAlignment>(alignment));
            }
        }
        if (local) {
            RecordLocalProperty(name);
        }
        changed_.Raise(*metadata, previous, value);
        return true;
    }

    if (IsAttachedPropertyName(name)) {
        const AttachedPropertyMetadata* metadata = nopeui::FindAttachedProperty(name);
        return SetAttachedValue(*metadata, value, local);
    }

    std::size_t count = 0;
    const PropertyMetadata* table = owner_->ControlPropertyTable(&count);
    const PropertyMetadata* metadata = FindMetadata(table, count, name);
    if (metadata == nullptr || !TypeMatches(metadata->type, value)) {
        return false;
    }
    PropertyValue old = metadata->default_value;
    owner_->GetControlProperty(name, &old);
    if (!owner_->SetControlProperty(name, value)) {
        return false;
    }
    if (local) {
        RecordLocalProperty(name);
    }
    changed_.Raise(*metadata, old, value);
    if (HasFlag(metadata->flags, PropertyFlags::AffectsMeasure)) {
        owner_->InvalidateLayout();
    } else if (HasFlag(metadata->flags, PropertyFlags::AffectsRender)) {
        owner_->Invalidate();
    }
    return true;
}

bool PropertyStore::SetAttachedValue(
    const AttachedPropertyMetadata& metadata,
    const PropertyValue& value,
    bool local) noexcept {
    if (!TypeMatches(metadata.type, value)) {
        return false;
    }
    for (auto& entry : attached_) {
        if (entry.metadata == &metadata) {
            entry.value = value;
            if (local) {
                entry.local = true;
                RecordLocalProperty(metadata.name);
            }
            return true;
        }
    }
    attached_.push_back(AttachedEntry{&metadata, value, local});
    if (local) {
        RecordLocalProperty(metadata.name);
    }
    return true;
}

bool PropertyStore::GetAttachedProperty(
    std::wstring_view name, PropertyValue* value) const noexcept {
    const AttachedPropertyMetadata* metadata = nopeui::FindAttachedProperty(name);
    if (metadata == nullptr) {
        return false;
    }
    if (const PropertyValue* stored = FindAttachedProperty(*metadata)) {
        *value = *stored;
    } else {
        *value = metadata->default_value;
    }
    return true;
}

const PropertyValue* PropertyStore::FindAttachedProperty(
    const AttachedPropertyMetadata& metadata) const noexcept {
    for (const auto& entry : attached_) {
        if (entry.metadata == &metadata) {
            return &entry.value;
        }
    }
    return nullptr;
}

void PropertyStore::AddTrigger(const void* owner, const PropertyTrigger& trigger) noexcept {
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
    auto subscription = Subscribe(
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

void PropertyStore::RefreshTriggers() noexcept {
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

void PropertyStore::EvaluateTriggeredProperty(std::wstring_view name) noexcept {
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

void PropertyStore::SetTriggerValue(
    std::wstring_view name, const PropertyValue& value) noexcept {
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

void PropertyStore::ClearTriggerValue(std::wstring_view name) noexcept {
    auto found = trigger_values_.find(std::wstring(name));
    if (found == trigger_values_.end()) {
        return;
    }
    trigger_values_.erase(found);
    ResetToFallback(name);
}

void PropertyStore::ClearStyleValues() noexcept {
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
        ResetToFallback(name);
    }
}

void PropertyStore::RemoveTriggers(const void* owner) noexcept {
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
