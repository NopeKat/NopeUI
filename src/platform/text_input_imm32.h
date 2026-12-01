#ifndef NOPEUI_SRC_PLATFORM_TEXT_INPUT_IMM32_H_
#define NOPEUI_SRC_PLATFORM_TEXT_INPUT_IMM32_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include "nopeui/base/text_input.h"

namespace nopeui {

// IMM32 implementation of TextInput. All imm32.h calls live here so a future
// TSF backend can replace this file without touching controls or Window.
class Imm32TextInput final : public TextInput {
public:
    Imm32TextInput(HWND hwnd, float dpi_scale) noexcept;

    void SetClient(TextInputClient* client) noexcept override;
    TextInputClient* Client() const noexcept override;
    void BeginComposition() noexcept override;
    void UpdateComposition(TextInputChanges changes) noexcept override;
    void EndComposition() noexcept override;
    void CancelComposition() noexcept override;
    void UpdateCandidateAnchor() noexcept override;
    void SetDpiScale(float dpi_scale) noexcept override;

private:
    HWND hwnd_ = nullptr;
    float dpi_scale_ = 1.0f;
    TextInputClient* client_ = nullptr;
};

}  // namespace nopeui

#endif  // NOPEUI_SRC_PLATFORM_TEXT_INPUT_IMM32_H_
