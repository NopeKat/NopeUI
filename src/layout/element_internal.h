#ifndef NOPEUI_LAYOUT_ELEMENT_INTERNAL_H_
#define NOPEUI_LAYOUT_ELEMENT_INTERNAL_H_

#include "nopeui/layout/element.h"

#include <algorithm>

// Property metadata and small helpers shared by the element translation units.
// They are inline so every unit sees the same metadata addresses.

namespace nopeui {

inline const PropertyMetadata kIsEnabledProperty{
    L"IsEnabled", PropertyValueType::Bool, PropertyFlags::AffectsRender, PropertyValue(true)};
inline const PropertyMetadata kForegroundProperty{
    L"Foreground", PropertyValueType::Color,
    PropertyFlags::Inherits | PropertyFlags::AffectsRender,
    PropertyValue(static_cast<std::uint32_t>(0))};

// Layout inputs live on every element, so a panel never has to know which
// child types accept margins. Alignment uses the enum order as its int value.
inline const PropertyMetadata kLayoutProperties[] = {
    {L"Margin", PropertyValueType::Thickness, PropertyFlags::AffectsMeasure,
     PropertyValue(Thickness{})},
    {L"Width", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"Height", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"MinWidth", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"MinHeight", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"MaxWidth", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"MaxHeight", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(0.0f)},
    {L"HorizontalAlignment", PropertyValueType::Int, PropertyFlags::AffectsMeasure,
     PropertyValue(static_cast<int>(HorizontalAlignment::Stretch))},
    {L"VerticalAlignment", PropertyValueType::Int, PropertyFlags::AffectsMeasure,
     PropertyValue(static_cast<int>(VerticalAlignment::Stretch))},
};

inline const PropertyMetadata* FindMetadata(
    const PropertyMetadata* table,
    std::size_t count,
    std::wstring_view name) noexcept {
    for (std::size_t index = 0; index < count; ++index) {
        if (std::wstring_view(table[index].name) == name) {
            return &table[index];
        }
    }
    return nullptr;
}

inline const PropertyMetadata* FindBaseMetadata(std::wstring_view name) noexcept {
    if (name == L"IsEnabled") {
        return &kIsEnabledProperty;
    }
    if (name == L"Foreground") {
        return &kForegroundProperty;
    }
    return FindMetadata(kLayoutProperties, std::size(kLayoutProperties), name);
}

inline bool TypeMatches(PropertyValueType type, const PropertyValue& value) noexcept {
    return type == value.Type();
}

inline float ClampWidth(
    float value,
    float explicit_width,
    float min_width,
    float max_width) noexcept {
    float width = explicit_width > 0.0f ? explicit_width : value;
    if (max_width > 0.0f) {
        width = std::min(width, max_width);
    }
    if (min_width > 0.0f) {
        width = std::max(width, min_width);
    }
    return std::max(0.0f, width);
}

inline float ClampHeight(
    float value,
    float explicit_height,
    float min_height,
    float max_height) noexcept {
    float height = explicit_height > 0.0f ? explicit_height : value;
    if (max_height > 0.0f) {
        height = std::min(height, max_height);
    }
    if (min_height > 0.0f) {
        height = std::max(height, min_height);
    }
    return std::max(0.0f, height);
}


}  // namespace nopeui

#endif
