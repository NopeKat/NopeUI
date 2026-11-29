#ifndef NOPEUI_MARKUP_XAML_INTERNAL_H_
#define NOPEUI_MARKUP_XAML_INTERNAL_H_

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

}  // namespace nopeui::xaml::detail

#endif  // NOPEUI_MARKUP_XAML_INTERNAL_H_
