#include "text_input_imm32.h"

#include <imm.h>

#include <cstddef>
#include <string>

namespace nopeui {
namespace {

std::wstring ReadImeString(HWND hwnd, DWORD type) {
    HIMC context = ImmGetContext(hwnd);
    if (context == nullptr) {
        return {};
    }
    const LONG bytes = ImmGetCompositionStringW(context, type, nullptr, 0);
    std::wstring text;
    if (bytes > 0) {
        text.resize(static_cast<std::size_t>(bytes) / sizeof(wchar_t));
        ImmGetCompositionStringW(
            context,
            type,
            text.data(),
            static_cast<DWORD>(bytes));
    }
    ImmReleaseContext(hwnd, context);
    return text;
}

}  // namespace

Imm32TextInput::Imm32TextInput(HWND hwnd, float dpi_scale) noexcept
    : hwnd_(hwnd), dpi_scale_(dpi_scale) {}

void Imm32TextInput::SetClient(TextInputClient* client) noexcept {
    client_ = client;
}

TextInputClient* Imm32TextInput::Client() const noexcept {
    return client_;
}

void Imm32TextInput::BeginComposition() noexcept {
    if (client_ != nullptr) {
        client_->OnCompositionStart();
    }
    UpdateCandidateAnchor();
}

void Imm32TextInput::UpdateComposition(TextInputChanges changes) noexcept {
    if (client_ == nullptr || hwnd_ == nullptr) {
        return;
    }
    // Keep the native order: a committed result is written before the next
    // preview is shown, matching the old WM_IME_COMPOSITION handler.
    if (changes.result) {
        client_->OnCompositionCommit(ReadImeString(hwnd_, GCS_RESULTSTR));
    }
    if (changes.composition) {
        client_->OnCompositionUpdate(ReadImeString(hwnd_, GCS_COMPSTR));
    }
}

void Imm32TextInput::EndComposition() noexcept {
    if (client_ != nullptr) {
        client_->OnCompositionCancel();
    }
}

void Imm32TextInput::CancelComposition() noexcept {
    EndComposition();
}

void Imm32TextInput::UpdateCandidateAnchor() noexcept {
    if (client_ == nullptr || hwnd_ == nullptr) {
        return;
    }
    // The mode is part of the client contract; IMM32 places every current mode
    // at the caret, while TSF will use it to pick its UI element.
    (void)client_->InputOptions();

    HIMC context = ImmGetContext(hwnd_);
    if (context == nullptr) {
        return;
    }
    const Point anchor = ScaleCandidateAnchor(client_->CandidateAnchor(), dpi_scale_);
    COMPOSITIONFORM form{};
    form.dwStyle = CFS_POINT;
    form.ptCurrentPos.x = static_cast<LONG>(anchor.x);
    form.ptCurrentPos.y = static_cast<LONG>(anchor.y);
    ImmSetCompositionWindow(context, &form);
    ImmReleaseContext(hwnd_, context);
}

void Imm32TextInput::SetDpiScale(float dpi_scale) noexcept {
    dpi_scale_ = dpi_scale > 0.0f ? dpi_scale : 1.0f;
}

}  // namespace nopeui
