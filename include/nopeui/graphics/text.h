#ifndef NOPEUI_GRAPHICS_TEXT_H_
#define NOPEUI_GRAPHICS_TEXT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/base/result.h"

struct ID2D1RenderTarget;

namespace nopeui::graphics {

enum class TextAlignment {
    Leading,
    Center,
    Trailing,
};

struct TextStyle {
    float size = 14.0f;
    bool bold = false;
    std::wstring font_family = L"Segoe UI";
    TextAlignment alignment = TextAlignment::Leading;
    // Multiplier for the default line height; 0 keeps the font's natural spacing.
    float line_spacing = 0.0f;
    bool wrap = false;
    bool ellipsis = false;
};

inline bool operator==(const TextStyle& left, const TextStyle& right) noexcept {
    return left.size == right.size &&
           left.bold == right.bold &&
           left.font_family == right.font_family &&
           left.alignment == right.alignment &&
           left.line_spacing == right.line_spacing &&
           left.wrap == right.wrap &&
           left.ellipsis == right.ellipsis;
}

inline bool operator!=(const TextStyle& left, const TextStyle& right) noexcept {
    return !(left == right);
}

// One laid-out run of text. Measure() is valid after creation. max_width bounds
// wrapping, alignment and trimming; it does not clip drawing.
//
// The interface stays small on purpose: a platform backend that owns its own
// text stack implements it, while the built-in DirectWrite run remains the
// default behind TextRun::Create.
class TextRun {
public:
    virtual ~TextRun();

    virtual Size Measure() const noexcept = 0;

    // Horizontal caret position for a character index, in layout coordinates.
    virtual float CaretX(std::size_t index) const noexcept = 0;

    // Nearest character boundary to a layout-space x coordinate.
    virtual std::size_t IndexFromX(float x) const noexcept = 0;

    virtual void Draw(ID2D1RenderTarget* target, Point origin, std::uint32_t color) const noexcept = 0;

    static Result<std::unique_ptr<TextRun>> Create(
        std::wstring_view text,
        const TextStyle& style,
        float max_width = 8192.0f) noexcept;

    // Builds the built-in run without asking the installed shaper, so a
    // platform-provided text stack can reuse it instead of reimplementing
    // DirectWrite.
    static Result<std::unique_ptr<TextRun>> CreateBuiltin(
        std::wstring_view text,
        const TextStyle& style,
        float max_width = 8192.0f) noexcept;
};

// Provides shaped runs for TextRun::Create. The built-in provider is
// DirectWrite; a backend installs its own before it creates any text.
class TextShaper {
public:
    virtual ~TextShaper();

    virtual Result<std::unique_ptr<TextRun>> Create(
        std::wstring_view text,
        const TextStyle& style,
        float max_width) noexcept = 0;
};

// Installs the shaping provider used by later calls to TextRun::Create.
// Passing nullptr restores the built-in DirectWrite provider.
void SetTextShaper(TextShaper* shaper) noexcept;

TextShaper* CurrentTextShaper() noexcept;

}  // namespace nopeui::graphics

#endif  // NOPEUI_GRAPHICS_TEXT_H_
