#ifndef NOPEUI_CONTROLS_TEXT_BOX_INTERNAL_H_
#define NOPEUI_CONTROLS_TEXT_BOX_INTERNAL_H_

#include <cstddef>
#include <string>

#include "nopeui/theme/corner_radius.h"

namespace nopeui {
namespace detail {

// Layout numbers shared by the measure, paint and input code of TextBox.
inline constexpr float kPaddingX = 10.0f;
inline constexpr float kPaddingY = 8.0f;
inline constexpr float kMinHeight = 32.0f;
inline constexpr float kCornerRadius = corner::kControl;

inline bool IsHighSurrogate(wchar_t value) noexcept {
    return value >= 0xD800 && value <= 0xDBFF;
}

inline bool IsLowSurrogate(wchar_t value) noexcept {
    return value >= 0xDC00 && value <= 0xDFFF;
}

// Caret steps and deletion work on code points so a surrogate pair is never
// split in half.
inline std::size_t PreviousCharacter(
    const std::wstring& text,
    std::size_t position) noexcept {
    if (position == 0) {
        return 0;
    }
    if (position >= 2 && IsLowSurrogate(text[position - 1]) &&
        IsHighSurrogate(text[position - 2])) {
        return position - 2;
    }
    return position - 1;
}

inline std::size_t NextCharacter(
    const std::wstring& text,
    std::size_t position) noexcept {
    if (position >= text.size()) {
        return text.size();
    }
    if (position + 1 < text.size() && IsHighSurrogate(text[position]) &&
        IsLowSurrogate(text[position + 1])) {
        return position + 2;
    }
    return position + 1;
}

}  // namespace detail
}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_TEXT_BOX_INTERNAL_H_
