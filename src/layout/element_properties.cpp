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

bool Element::SetAttachedProperty(
    const AttachedPropertyMetadata& metadata,
    const PropertyValue& value) noexcept {
    return properties_.SetAttachedValue(metadata, value, true);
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
    return properties_.GetAttachedProperty(name, value);
}

const PropertyValue* Element::FindAttachedProperty(
    const AttachedPropertyMetadata& metadata) const noexcept {
    return properties_.FindAttachedProperty(metadata);
}

bool Element::GetProperty(std::wstring_view name, PropertyValue* value) const noexcept {
    return properties_.GetProperty(name, value);
}

bool Element::SetProperty(std::wstring_view name, const PropertyValue& value) noexcept {
    return properties_.SetProperty(name, value);
}

bool Element::ApplyStyleProperty(std::wstring_view name, const PropertyValue& value) noexcept {
    return properties_.ApplyStyleProperty(name, value);
}

bool Element::ClearValue(std::wstring_view name) noexcept {
    return properties_.ClearValue(name);
}

bool Element::HasLocalProperty(std::wstring_view name) const noexcept {
    return properties_.HasLocalProperty(name);
}

void Element::RaiseControlPropertyChange(
    std::wstring_view name,
    const PropertyValue& previous,
    const PropertyValue& value) noexcept {
    properties_.RaiseControlPropertyChange(name, previous, value);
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
