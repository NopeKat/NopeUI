#include "nopeui/markup/xaml.h"

#include <cstdint>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"

#include "xaml_internal.h"

namespace nopeui {
namespace xaml {
namespace detail {

// Scalar parsing: the bool, number, colour, thickness and grid length forms
// that both attribute values and resource values go through.
bool ParseBool(std::wstring_view raw, bool* out) {
    const std::wstring value = Trim(raw);
    if (value == L"true" || value == L"True" || value == L"1") {
        *out = true;
        return true;
    }
    if (value == L"false" || value == L"False" || value == L"0") {
        *out = false;
        return true;
    }
    return false;
}

bool ParseFloat(std::wstring_view raw, float* out) {
    const std::wstring value = Trim(raw);
    if (value.empty()) {
        return false;
    }
    wchar_t* end = nullptr;
    const float parsed = std::wcstof(value.c_str(), &end);
    if (end == nullptr || *end != L'\0') {
        return false;
    }
    *out = parsed;
    return true;
}

bool ParseDouble(std::wstring_view raw, double* out) {
    const std::wstring value = Trim(raw);
    if (value.empty()) {
        return false;
    }
    wchar_t* end = nullptr;
    const double parsed = std::wcstod(value.c_str(), &end);
    if (end == nullptr || *end != L'\0') {
        return false;
    }
    *out = parsed;
    return true;
}

bool ParseInt(std::wstring_view raw, int* out) {
    const std::wstring value = Trim(raw);
    if (value.empty()) {
        return false;
    }
    wchar_t* end = nullptr;
    const long parsed = std::wcstol(value.c_str(), &end, 10);
    if (end == nullptr || *end != L'\0') {
        return false;
    }
    *out = static_cast<int>(parsed);
    return true;
}

bool ParseColor(std::wstring_view raw, std::uint32_t* out) {
    std::wstring value = Trim(raw);
    if (value.size() > 2 && value[0] == L'0' && (value[1] == L'x' || value[1] == L'X')) {
        value.erase(0, 2);
    } else if (!value.empty() && value[0] == L'#') {
        value.erase(0, 1);
    }
    if (value.size() != 6) {
        return false;
    }
    std::uint32_t color = 0;
    for (wchar_t digit : value) {
        if (!IsHexDigit(digit)) {
            return false;
        }
        color = color * 16u + static_cast<std::uint32_t>(HexValue(digit));
    }
    *out = color;
    return true;
}

bool ParseThickness(std::wstring_view raw, Thickness* out) {
    std::vector<std::wstring> parts;
    std::size_t start = 0;
    while (start <= raw.size()) {
        const std::size_t comma = raw.find(L',', start);
        parts.push_back(Trim(raw.substr(start, comma == std::wstring_view::npos
                                                   ? raw.size() - start
                                                   : comma - start)));
        if (comma == std::wstring_view::npos) {
            break;
        }
        start = comma + 1;
    }
    std::vector<float> values;
    for (const std::wstring& part : parts) {
        float value = 0.0f;
        if (!ParseFloat(part, &value)) {
            return false;
        }
        values.push_back(value);
    }
    if (values.size() == 1) {
        out->left = values[0];
        out->top = values[0];
        out->right = values[0];
        out->bottom = values[0];
    } else if (values.size() == 2) {
        out->left = values[0];
        out->right = values[0];
        out->top = values[1];
        out->bottom = values[1];
    } else if (values.size() == 4) {
        out->left = values[0];
        out->top = values[1];
        out->right = values[2];
        out->bottom = values[3];
    } else {
        return false;
    }
    return true;
}

// Grid track syntax: "120" (fixed), "Auto", "*" or "2*" (weighted star).
bool ParseGridLength(std::wstring_view raw, GridLength* out) {
    const std::wstring value = Trim(raw);
    if (value == L"Auto") {
        *out = AutoLength();
        return true;
    }
    if (value == L"*") {
        *out = StarLength(1.0f);
        return true;
    }
    if (value.size() > 1 && value.back() == L'*') {
        float weight = 1.0f;
        if (!ParseFloat(value.substr(0, value.size() - 1), &weight)) {
            return false;
        }
        *out = StarLength(weight);
        return true;
    }
    float pixels = 0.0f;
    if (value.back() == L'%') {
        // "25%" is a share of the measured axis, not a fixed track.
        if (!ParseFloat(value.substr(0, value.size() - 1), &pixels)) {
            return false;
        }
        *out = PercentLength(pixels / 100.0f);
        return true;
    }
    if (!ParseFloat(value, &pixels)) {
        return false;
    }
    *out = PixelLength(pixels);
    return true;
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
