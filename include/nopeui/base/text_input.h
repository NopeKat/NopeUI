#ifndef NOPEUI_BASE_TEXT_INPUT_H_
#define NOPEUI_BASE_TEXT_INPUT_H_

#include <cstdint>
#include <string_view>

#include "nopeui/base/geometry.h"

namespace nopeui {

// Input modes a text client can offer. Password and multiline are part of the
// contract now so a TSF backend can be added without another interface break.
enum class TextInputKind {
    Plain,
    Password,
    Multiline,
};

struct TextInputOptions {
    TextInputKind kind = TextInputKind::Plain;
};

// Client side of text input, implemented by the element that owns the caret.
// The default methods keep non-editing elements inert.
class TextInputClient {
public:
    virtual ~TextInputClient() = default;

    virtual void OnCompositionStart() noexcept {}
    virtual void OnCompositionUpdate(std::wstring_view) noexcept {}
    virtual void OnCompositionCommit(std::wstring_view) noexcept {}
    virtual void OnCompositionCancel() noexcept {}

    // Client-space DIPs, matching Element::ImeCaretPoint().
    virtual Point CandidateAnchor() const noexcept {
        return Point{};
    }
    virtual TextInputOptions InputOptions() const noexcept {
        return {};
    }
};

// What changed in the native composition, without exposing native constants.
struct TextInputChanges {
    bool composition = false;
    bool result = false;
};

// Platform side of text input. IMM32 is the current backend; a TSF backend can
// replace it without changing controls or the window message route.
class TextInput {
public:
    virtual ~TextInput() = default;

    virtual void SetClient(TextInputClient* client) noexcept = 0;
    virtual TextInputClient* Client() const noexcept = 0;
    virtual void BeginComposition() noexcept = 0;
    virtual void UpdateComposition(TextInputChanges changes) noexcept = 0;
    virtual void EndComposition() noexcept = 0;
    virtual void CancelComposition() noexcept = 0;
    virtual void UpdateCandidateAnchor() noexcept = 0;
    virtual void SetDpiScale(float dpi_scale) noexcept = 0;
};

// DIP to physical pixel conversion shared by the backend and its tests.
inline Point ScaleCandidateAnchor(Point anchor, float dpi_scale) noexcept {
    const float scale = dpi_scale > 0.0f ? dpi_scale : 1.0f;
    return Point{anchor.x * scale, anchor.y * scale};
}

}  // namespace nopeui

#endif  // NOPEUI_BASE_TEXT_INPUT_H_
