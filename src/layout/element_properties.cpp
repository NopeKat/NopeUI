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

void Element::SetForeground(std::uint32_t color) noexcept {
    if (has_foreground_ && foreground_ == color) {
        return;
    }
    has_foreground_ = true;
    foreground_ = color;
    Invalidate();
}

std::uint32_t Element::Foreground() const noexcept {
    const Element* node = this;
    while (node != nullptr) {
        if (node->has_foreground_) {
            return node->foreground_;
        }
        node = node->parent_;
    }
    return 0;
}

bool Element::HasForeground() const noexcept {
    const Element* node = this;
    while (node != nullptr) {
        if (node->has_foreground_) {
            return true;
        }
        node = node->parent_;
    }
    return false;
}

std::uint32_t Element::ForegroundOr(std::uint32_t fallback) const noexcept {
    const Element* node = this;
    while (node != nullptr) {
        if (node->has_foreground_) {
            return node->foreground_;
        }
        node = node->parent_;
    }
    return fallback;
}

bool Element::SetAttachedValue(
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

bool Element::SetAttachedProperty(
    const AttachedPropertyMetadata& metadata,
    const PropertyValue& value) noexcept {
    return SetAttachedValue(metadata, value, true);
}

bool Element::SetAttachedProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    const AttachedPropertyMetadata* metadata = nopeui::FindAttachedProperty(name);
    if (metadata == nullptr) {
        return false;
    }
    return SetAttachedProperty(*metadata, value);
}

bool Element::GetAttachedProperty(std::wstring_view name, PropertyValue* value) const noexcept {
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

const PropertyValue* Element::FindAttachedProperty(
    const AttachedPropertyMetadata& metadata) const noexcept {
    for (const auto& entry : attached_) {
        if (entry.metadata == &metadata) {
            return &entry.value;
        }
    }
    return nullptr;
}

bool Element::GetProperty(std::wstring_view name, PropertyValue* value) const noexcept {
    if (name == L"IsEnabled") {
        *value = PropertyValue(enabled_);
        return true;
    }
    if (name == L"Foreground") {
        *value = PropertyValue(Foreground());
        return true;
    }
    if (name == L"Margin") {
        *value = PropertyValue(margin_);
        return true;
    }
    if (name == L"Width") {
        *value = PropertyValue(width_);
        return true;
    }
    if (name == L"Height") {
        *value = PropertyValue(height_);
        return true;
    }
    if (name == L"MinWidth") {
        *value = PropertyValue(min_width_);
        return true;
    }
    if (name == L"MinHeight") {
        *value = PropertyValue(min_height_);
        return true;
    }
    if (name == L"MaxWidth") {
        *value = PropertyValue(max_width_);
        return true;
    }
    if (name == L"MaxHeight") {
        *value = PropertyValue(max_height_);
        return true;
    }
    if (name == L"HorizontalAlignment") {
        *value = PropertyValue(static_cast<int>(horizontal_alignment_));
        return true;
    }
    if (name == L"VerticalAlignment") {
        *value = PropertyValue(static_cast<int>(vertical_alignment_));
        return true;
    }
    if (IsAttachedPropertyName(name)) {
        return GetAttachedProperty(name, value);
    }

    std::size_t count = 0;
    const PropertyMetadata* table = ControlPropertyTable(&count);
    const PropertyMetadata* metadata = FindMetadata(table, count, name);
    if (metadata == nullptr) {
        return false;
    }
    if (GetControlProperty(name, value)) {
        return true;
    }
    *value = metadata->default_value;
    return true;
}

bool Element::SetProperty(std::wstring_view name, const PropertyValue& value) noexcept {
    return SetPropertyCore(name, value, true);
}

bool Element::ApplyStyleProperty(std::wstring_view name, const PropertyValue& value) noexcept {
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

bool Element::ClearValue(std::wstring_view name) noexcept {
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
        SetPropertyCore(name, StyleOrDefault(name), false);
        // A trigger that lost to the local value gets another chance.
        RefreshTriggers();
    }
    return true;
}

bool Element::HasLocalProperty(std::wstring_view name) const noexcept {
    for (const std::wstring& local : local_properties_) {
        if (std::wstring_view(local) == name) {
            return true;
        }
    }
    return false;
}

void Element::RecordLocalProperty(std::wstring_view name) noexcept {
    if (HasLocalProperty(name)) {
        return;
    }
    local_properties_.emplace_back(name);
}

PropertyValue Element::StyleOrDefault(std::wstring_view name) const noexcept {    const auto found = style_values_.find(std::wstring(name));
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
    const PropertyMetadata* table = ControlPropertyTable(&count);
    if (const PropertyMetadata* metadata = FindMetadata(table, count, name)) {
        return metadata->default_value;
    }
    return PropertyValue();
}

void Element::RaiseControlPropertyChange(
    std::wstring_view name,
    const PropertyValue& previous,
    const PropertyValue& value) noexcept {
    std::size_t count = 0;
    const PropertyMetadata* table = ControlPropertyTable(&count);
    for (std::size_t index = 0; index < count; ++index) {
        if (name == table[index].name) {
            property_changed_.Raise(table[index], previous, value);
            return;
        }
    }
}

bool Element::SetPropertyCore(
    std::wstring_view name,
    const PropertyValue& value,
    bool local) noexcept {
    if (name == L"IsEnabled") {
        bool enabled = true;
        if (!value.AsBool(&enabled)) {
            return false;
        }
        SetEnabled(enabled);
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
        const bool was_set = has_foreground_;
        const std::uint32_t old = foreground_;
        SetForeground(color);
        if (local) {
            RecordLocalProperty(name);
        }
        if (!was_set || old != foreground_) {
            property_changed_.Raise(
                kForegroundProperty, PropertyValue(was_set ? old : 0), PropertyValue(foreground_));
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
            SetMargin(margin);
        } else if (name == L"Width" || name == L"Height" || name == L"MinWidth" ||
                   name == L"MinHeight" || name == L"MaxWidth" || name == L"MaxHeight") {
            float number = 0.0f;
            if (!value.AsFloat(&number)) {
                return false;
            }
            if (name == L"Width") {
                SetWidth(number);
            } else if (name == L"Height") {
                SetHeight(number);
            } else if (name == L"MinWidth") {
                SetMinWidth(number);
            } else if (name == L"MinHeight") {
                SetMinHeight(number);
            } else if (name == L"MaxWidth") {
                SetMaxWidth(number);
            } else {
                SetMaxHeight(number);
            }
        } else {
            int alignment = 0;
            if (!value.AsInt(&alignment) || alignment < 0 || alignment > 3) {
                return false;
            }
            if (name == L"HorizontalAlignment") {
                SetHorizontalAlignment(static_cast<HorizontalAlignment>(alignment));
            } else {
                SetVerticalAlignment(static_cast<VerticalAlignment>(alignment));
            }
        }
        if (local) {
            RecordLocalProperty(name);
        }
        property_changed_.Raise(*metadata, previous, value);
        return true;
    }

    if (IsAttachedPropertyName(name)) {
        const AttachedPropertyMetadata* metadata = nopeui::FindAttachedProperty(name);
        return SetAttachedValue(*metadata, value, local);
    }

    std::size_t count = 0;
    const PropertyMetadata* table = ControlPropertyTable(&count);
    const PropertyMetadata* metadata = FindMetadata(table, count, name);
    if (metadata == nullptr || !TypeMatches(metadata->type, value)) {
        return false;
    }
    PropertyValue old = metadata->default_value;
    GetControlProperty(name, &old);
    if (!SetControlProperty(name, value)) {
        return false;
    }
    if (local) {
        RecordLocalProperty(name);
    }
    property_changed_.Raise(*metadata, old, value);
    if (HasFlag(metadata->flags, PropertyFlags::AffectsMeasure)) {
        InvalidateLayout();
    } else if (HasFlag(metadata->flags, PropertyFlags::AffectsRender)) {
        Invalidate();
    }
    return true;
}

std::vector<const PropertyMetadata*> Element::Properties() const {
    std::vector<const PropertyMetadata*> result;
    result.push_back(&kIsEnabledProperty);
    result.push_back(&kForegroundProperty);
    for (const auto& metadata : kLayoutProperties) {
        result.push_back(&metadata);
    }
    std::size_t count = 0;
    const PropertyMetadata* table = ControlPropertyTable(&count);
    for (std::size_t index = 0; index < count; ++index) {
        result.push_back(&table[index]);
    }
    return result;
}

const PropertyMetadata* Element::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = 0;
    }
    return nullptr;
}

bool Element::GetControlProperty(std::wstring_view, PropertyValue*) const noexcept {
    return false;
}

bool Element::SetControlProperty(std::wstring_view, const PropertyValue&) noexcept {
    return false;
}

}  // namespace nopeui
