#include "nopeui/controls/text_box.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

#include "nopeui/graphics/text.h"

#include "text_box_internal.h"

namespace nopeui {

using namespace detail;

namespace {

std::wstring ReadClipboardText() {
    if (OpenClipboard(nullptr) == FALSE) {
        return {};
    }
    std::wstring text;
    if (HANDLE handle = GetClipboardData(CF_UNICODETEXT); handle != nullptr) {
        const wchar_t* data = static_cast<const wchar_t*>(GlobalLock(handle));
        if (data != nullptr) {
            text.assign(data);
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return text;
}

bool WriteClipboardText(const std::wstring& text) {
    if (text.empty() || OpenClipboard(nullptr) == FALSE) {
        return false;
    }
    EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool written = false;
    if (handle != nullptr) {
        void* data = GlobalLock(handle);
        if (data != nullptr) {
            std::memcpy(data, text.c_str(), bytes);
            GlobalUnlock(handle);
            if (SetClipboardData(CF_UNICODETEXT, handle) != nullptr) {
                written = true;
            }
        }
        if (!written) {
            GlobalFree(handle);
        }
    }
    CloseClipboard();
    return written;
}

std::wstring ToSingleLine(std::wstring text) {
    for (wchar_t& character : text) {
        if (character == L'\r' || character == L'\n' || character == L'\t') {
            character = L' ';
        }
    }
    return text;
}
}  // namespace

void TextBox::OnPointerEnter() noexcept {
    hovered_ = true;
    Invalidate();
}

void TextBox::OnPointerLeave() noexcept {
    hovered_ = false;
    dragging_ = false;
    Invalidate();
}

void TextBox::OnPointerDown(Point point) noexcept {
    if (!IsEnabled()) {
        return;
    }
    ClearComposition();
    caret_visible_ = true;
    if (run_ == nullptr) {
        caret_ = 0;
        anchor_ = 0;
        dragging_ = true;
        Invalidate();
        return;
    }
    const float local_x = point.x - (bounds_.x + kPaddingX) + scroll_x_;
    const std::size_t index = run_->IndexFromX(std::max(0.0f, local_x));
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    caret_ = index;
    if (!shift) {
        anchor_ = index;
    }
    dragging_ = true;
    Invalidate();
}

void TextBox::OnPointerMove(Point point) noexcept {
    if (!dragging_ || run_ == nullptr) {
        return;
    }
    const float local_x = point.x - (bounds_.x + kPaddingX) + scroll_x_;
    caret_ = run_->IndexFromX(std::max(0.0f, local_x));
    caret_visible_ = true;
    Invalidate();
}

void TextBox::OnPointerUp(Point) noexcept {
    dragging_ = false;
}

bool TextBox::IsFocusable() const noexcept {
    return IsEnabled();
}

CursorType TextBox::Cursor() const noexcept {
    return IsEnabled() ? CursorType::Text : CursorType::Arrow;
}

bool TextBox::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

    if (ctrl) {
        switch (key) {
            case 'A':
                anchor_ = 0;
                caret_ = text_.size();
                Invalidate();
                return true;
            case 'C':
                if (HasSelection()) {
                    WriteClipboardText(
                        text_.substr(SelectionStart(), SelectionEnd() - SelectionStart()));
                }
                return true;
            case 'X':
                if (HasSelection()) {
                    RecordEdit();
                    WriteClipboardText(
                        text_.substr(SelectionStart(), SelectionEnd() - SelectionStart()));
                    DropSelection();
                    NotifyTextChanged();
                }
                return true;
            case 'V': {
                const std::wstring pasted = ToSingleLine(ReadClipboardText());
                if (pasted.empty()) {
                    return true;
                }
                RecordEdit();
                DropSelection();
                text_.insert(caret_, pasted);
                caret_ += pasted.size();
                anchor_ = caret_;
                RebuildRun();
                InvalidateLayout();
                NotifyTextChanged();
                return true;
            }
            case 'Z':
                // Shift+Z follows the common redo convention; plain Z undoes.
                if (shift) {
                    Redo();
                } else {
                    Undo();
                }
                return true;
            case 'Y':
                Redo();
                return true;
            default:
                break;
        }
    }

    switch (key) {
        case VK_BACK:
            if (HasSelection()) {
                RecordEdit();
                DropSelection();
                NotifyTextChanged();
            } else if (caret_ > 0) {
                RecordEdit();
                const std::size_t previous = PreviousCharacter(text_, caret_);
                text_.erase(previous, caret_ - previous);
                caret_ = previous;
                anchor_ = caret_;
                RebuildRun();
                InvalidateLayout();
                NotifyTextChanged();
            }
            return true;
        case VK_DELETE:
            if (HasSelection()) {
                RecordEdit();
                DropSelection();
                NotifyTextChanged();
            } else if (caret_ < text_.size()) {
                RecordEdit();
                const std::size_t next = NextCharacter(text_, caret_);
                text_.erase(caret_, next - caret_);
                RebuildRun();
                InvalidateLayout();
                NotifyTextChanged();
            }
            return true;
        case VK_LEFT:
            if (HasSelection() && !shift) {
                MoveCaret(SelectionStart(), false);
            } else {
                MoveCaret(PreviousCharacter(text_, caret_), shift);
            }
            return true;
        case VK_RIGHT:
            if (HasSelection() && !shift) {
                MoveCaret(SelectionEnd(), false);
            } else {
                MoveCaret(NextCharacter(text_, std::min(caret_, text_.size())), shift);
            }
            return true;
        case VK_HOME:
            MoveCaret(0, shift);
            return true;
        case VK_END:
            MoveCaret(text_.size(), shift);
            return true;
        case VK_RETURN:
            if (submit_) {
                submit_();
            }
            return true;
        default:
            return false;
    }
}

bool TextBox::OnChar(wchar_t character) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    if (character < 0x20 || character == 0x7F) {
        return false;
    }
    RecordEdit();
    if (HasSelection()) {
        DropSelection();
    }
    text_.insert(caret_, 1, character);
    ++caret_;
    anchor_ = caret_;
    RebuildRun();
    InvalidateLayout();
    NotifyTextChanged();
    return true;
}

void TextBox::OnImeStart() noexcept {
    composing_ = true;
}

void TextBox::OnImeComposition(std::wstring_view text) noexcept {
    composing_ = true;
    if (text.empty()) {
        composition_.clear();
        composition_run_.reset();
        Invalidate();
        return;
    }
    if (composition_.empty() && HasSelection()) {
        DropSelection();
    }
    composition_.assign(text);
    RebuildCompositionRun();
    Invalidate();
}

void TextBox::OnImeResult(std::wstring_view text) noexcept {
    if (text.empty()) {
        ClearComposition();
        Invalidate();
        return;
    }
    RecordEdit();
    if (HasSelection()) {
        DropSelection();
    }
    const std::wstring commit(text);
    text_.insert(caret_, commit);
    caret_ += commit.size();
    anchor_ = caret_;
    ClearComposition();
    RebuildRun();
    InvalidateLayout();
    NotifyTextChanged();
}

void TextBox::OnImeEnd() noexcept {
    ClearComposition();
    Invalidate();
}
}  // namespace nopeui
