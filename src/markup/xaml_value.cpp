#include "nopeui/markup/xaml.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "nopeui/base/geometry.h"
#include "nopeui/layout/element.h"

#include "xaml_internal.h"

namespace nopeui {
namespace xaml {
namespace detail {

std::wstring LocalName(std::wstring_view name) {
    const std::size_t colon = name.rfind(L':');
    return colon == std::wstring_view::npos
               ? std::wstring(name)
               : std::wstring(name.substr(colon + 1));
}

bool EndsWith(std::wstring_view value, std::wstring_view suffix) noexcept {
    return value.size() >= suffix.size() &&
           value.substr(value.size() - suffix.size()) == suffix;
}

bool StartsWith(std::wstring_view value, std::wstring_view prefix) noexcept {
    return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

std::u16string ToUtf16(std::wstring_view value) {
    std::u16string result;
    result.reserve(value.size());
    for (wchar_t character : value) {
        result.push_back(static_cast<char16_t>(character));
    }
    return result;
}

std::wstring Trim(std::wstring_view value) {
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && IsSpace(value[begin])) {
        ++begin;
    }
    while (end > begin && IsSpace(value[end - 1])) {
        --end;
    }
    return std::wstring(value.substr(begin, end - begin));
}

const Attribute* FindAttribute(const Node& node, std::wstring_view local_name) {
    for (const Attribute& attribute : node.attributes) {
        if (LocalName(attribute.name) == local_name) {
            return &attribute;
        }
    }
    return nullptr;
}

std::wstring AttributeValue(const Node& node, std::wstring_view local_name) {
    const Attribute* attribute = FindAttribute(node, local_name);
    return attribute != nullptr ? attribute->value : std::wstring();
}

bool PropertyTypeFor(Element& probe, std::wstring_view name, PropertyValueType* type) {
    for (const PropertyMetadata* metadata : probe.Properties()) {
        if (metadata != nullptr && std::wstring_view(metadata->name) == name) {
            *type = metadata->type;
            return true;
        }
    }
    return false;
}

bool ConvertPropertyValue(
    PropertyValueType type,
    std::wstring_view raw,
    PropertyValue* out) {
    bool boolean = false;
    int integer = 0;
    float single = 0.0f;
    double number = 0.0;
    std::uint32_t color = 0;
    switch (type) {
        case PropertyValueType::Bool:
            if (!ParseBool(raw, &boolean)) {
                return false;
            }
            *out = PropertyValue(boolean);
            return true;
        case PropertyValueType::Int:
            if (!ParseInt(raw, &integer)) {
                return false;
            }
            *out = PropertyValue(integer);
            return true;
        case PropertyValueType::Float:
            if (!ParseFloat(raw, &single)) {
                return false;
            }
            *out = PropertyValue(single);
            return true;
        case PropertyValueType::Double:
            if (!ParseDouble(raw, &number)) {
                return false;
            }
            *out = PropertyValue(number);
            return true;
        case PropertyValueType::Color:
            if (!ParseColor(raw, &color)) {
                return false;
            }
            *out = PropertyValue(color);
            return true;
        case PropertyValueType::String:
            *out = PropertyValue(std::wstring(raw));
            return true;
        case PropertyValueType::Thickness: {
            Thickness thickness;
            if (!ParseThickness(raw, &thickness)) {
                return false;
            }
            *out = PropertyValue(thickness);
            return true;
        }
    }
    return false;
}

bool ReadOnlyTextProperty(std::wstring_view tag, std::wstring_view property) {
    if (property == L"Text") {
        return tag == L"Button" || tag == L"Label" || tag == L"ToggleButton" ||
               tag == L"ToolTip";
    }
    if (property == L"Label") {
        return tag == L"CheckBox" || tag == L"RadioButton" || tag == L"ToggleSwitch";
    }
    return false;
}

bool IsStructuralAttribute(std::wstring_view name) {
    return name == L"Key" || name == L"Name" || name == L"Class" ||
           name == L"Ignorable" || name == L"xmlns";
}

std::wstring ResourceKey(std::wstring_view raw) {
    std::wstring value = Trim(raw);
    if (value.size() > 2 && value.front() == L'{' && value.back() == L'}') {
        std::wstring body = Trim(std::wstring_view(value).substr(1, value.size() - 2));
        const std::wstring_view prefix = L"StaticResource";
        if (body.size() > prefix.size() &&
            body.compare(0, prefix.size(), prefix) == 0 &&
            IsSpace(body[prefix.size()])) {
            return Trim(std::wstring_view(body).substr(prefix.size()));
        }
    }
    return value;
}

// {ThemeResource Accent} resolves through the element resource chain first and
// then the theme palette, which means it follows a theme switch.
bool ThemeResourceKey(std::wstring_view raw, std::wstring* key) {
    const std::wstring value = Trim(raw);
    if (value.size() < 3 || value.front() != L'{' || value.back() != L'}') {
        return false;
    }
    const std::wstring body = Trim(std::wstring_view(value).substr(1, value.size() - 2));
    const std::wstring_view prefix = L"ThemeResource";
    if (body.size() <= prefix.size() ||
        body.compare(0, prefix.size(), prefix) != 0 ||
        !IsSpace(body[prefix.size()])) {
        return false;
    }
    *key = Trim(std::wstring_view(body).substr(prefix.size()));
    return !key->empty();
}

bool TemplateBindingKey(std::wstring_view raw, std::wstring* property) {    std::wstring value = Trim(raw);
    if (value.size() < 3 || value.front() != L'{' || value.back() != L'}') {
        return false;
    }
    std::wstring body = Trim(std::wstring_view(value).substr(1, value.size() - 2));
    const std::wstring_view prefix = L"TemplateBinding";
    if (body.size() <= prefix.size() ||
        body.compare(0, prefix.size(), prefix) != 0 ||
        !IsSpace(body[prefix.size()])) {
        return false;
    }
    *property = Trim(std::wstring_view(body).substr(prefix.size()));
    return !property->empty();
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
