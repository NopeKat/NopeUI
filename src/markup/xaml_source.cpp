#include "xaml_internal.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace nopeui::xaml::detail {

// Source preparation: line ending normalisation and the entity decoder that
// every text and attribute value runs through.
std::wstring NormalizeSource(std::wstring_view source) {
    std::wstring result;
    result.reserve(source.size());
    std::size_t index = 0;
    if (!source.empty() && source.front() == 0xfeff) {
        index = 1;
    }
    while (index < source.size()) {
        const wchar_t value = source[index];
        if (value == L'\r') {
            if (index + 1 < source.size() && source[index + 1] == L'\n') {
                ++index;
            }
            result.push_back(L'\n');
        } else {
            result.push_back(value);
        }
        ++index;
    }
    return result;
}

bool DecodeEntities(std::wstring_view raw, std::wstring* out) {
    out->clear();
    for (std::size_t index = 0; index < raw.size(); ++index) {
        if (raw[index] != L'&') {
            out->push_back(raw[index]);
            continue;
        }
        const std::size_t semicolon = raw.find(L';', index + 1);
        if (semicolon == std::wstring_view::npos) {
            return false;
        }
        const std::wstring_view body = raw.substr(index + 1, semicolon - index - 1);
        if (body == L"amp") {
            out->push_back(L'&');
        } else if (body == L"lt") {
            out->push_back(L'<');
        } else if (body == L"gt") {
            out->push_back(L'>');
        } else if (body == L"quot") {
            out->push_back(L'"');
        } else if (body == L"apos") {
            out->push_back(L'\'');
        } else if (body.size() > 1 && body.front() == L'#') {
            std::uint32_t codepoint = 0;
            std::size_t start = 1;
            const bool hex = body.size() > 2 && (body[1] == L'x' || body[1] == L'X');
            if (hex) {
                start = 2;
            }
            if (start >= body.size()) {
                return false;
            }
            for (std::size_t part = start; part < body.size(); ++part) {
                const wchar_t digit = body[part];
                if (hex) {
                    if (!IsHexDigit(digit)) {
                        return false;
                    }
                    codepoint = codepoint * 16u + static_cast<std::uint32_t>(HexValue(digit));
                } else {
                    if (digit < L'0' || digit > L'9') {
                        return false;
                    }
                    codepoint = codepoint * 10u + static_cast<std::uint32_t>(digit - L'0');
                }
                if (codepoint > 0x10ffffu) {
                    return false;
                }
            }
            if (codepoint >= 0xd800u && codepoint <= 0xdfffu) {
                return false;
            }
            if (codepoint <= 0xffffu) {
                out->push_back(static_cast<wchar_t>(codepoint));
            } else {
                codepoint -= 0x10000u;
                out->push_back(static_cast<wchar_t>(0xd800u + (codepoint >> 10u)));
                out->push_back(static_cast<wchar_t>(0xdc00u + (codepoint & 0x3ffu)));
            }
        } else {
            return false;
        }
        index = semicolon;
    }
    return true;
}

}  // namespace nopeui::xaml::detail
