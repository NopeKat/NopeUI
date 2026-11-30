#ifndef NOPEUI_MARKUP_XAML_INTERNAL_H_
#define NOPEUI_MARKUP_XAML_INTERNAL_H_

#include <cstdint>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/layout/element.h"
#include "nopeui/markup/xaml.h"
#include "nopeui/properties/property_value.h"

namespace nopeui::xaml::detail {

// Character tests shared by the document parser and the value converters.
inline bool IsSpace(wchar_t value) noexcept {
    return value == L' ' || value == L'\t' || value == L'\n' || value == L'\r';
}

inline bool IsHexDigit(wchar_t value) noexcept {
    return (value >= L'0' && value <= L'9') || (value >= L'a' && value <= L'f') ||
           (value >= L'A' && value <= L'F');
}

inline int HexValue(wchar_t value) noexcept {
    if (value >= L'0' && value <= L'9') {
        return static_cast<int>(value - L'0');
    }
    if (value >= L'a' && value <= L'f') {
        return static_cast<int>(value - L'a') + 10;
    }
    return static_cast<int>(value - L'A') + 10;
}

// Defined by the source unit: text preparation shared with the parser.
std::wstring NormalizeSource(std::wstring_view source);
bool DecodeEntities(std::wstring_view raw, std::wstring* out);

// Defined by the value unit: name, attribute and value conversion helpers
// shared by the loader and by anything else that reads markup attributes.
std::wstring LocalName(std::wstring_view name);
bool EndsWith(std::wstring_view value, std::wstring_view suffix) noexcept;
bool StartsWith(std::wstring_view value, std::wstring_view prefix) noexcept;
std::u16string ToUtf16(std::wstring_view value);
std::wstring Trim(std::wstring_view value);
const Attribute* FindAttribute(const Node& node, std::wstring_view local_name);
std::wstring AttributeValue(const Node& node, std::wstring_view local_name);
bool ParseBool(std::wstring_view raw, bool* out);
bool ParseFloat(std::wstring_view raw, float* out);
bool ParseDouble(std::wstring_view raw, double* out);
bool ParseInt(std::wstring_view raw, int* out);
bool ParseColor(std::wstring_view raw, std::uint32_t* out);
bool ParseThickness(std::wstring_view raw, Thickness* out);
bool ParseGridLength(std::wstring_view raw, GridLength* out);
bool PropertyTypeFor(Element& probe, std::wstring_view name, PropertyValueType* type);
bool ConvertPropertyValue(
    PropertyValueType type,
    std::wstring_view raw,
    PropertyValue* out);
bool ReadOnlyTextProperty(std::wstring_view tag, std::wstring_view property);
bool IsStructuralAttribute(std::wstring_view name);
std::wstring ResourceKey(std::wstring_view raw);
bool ThemeResourceKey(std::wstring_view raw, std::wstring* key);
bool TemplateBindingKey(std::wstring_view raw, std::wstring* property);

}  // namespace nopeui::xaml::detail

#endif  // NOPEUI_MARKUP_XAML_INTERNAL_H_
