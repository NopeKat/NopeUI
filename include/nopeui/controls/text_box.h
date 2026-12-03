#ifndef NOPEUI_CONTROLS_TEXT_BOX_H_
#define NOPEUI_CONTROLS_TEXT_BOX_H_

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Single-line editable text field with caret, selection, clipboard, IME
// composition, submit handling and a placeholder.
class TextBox : public Element {
public:
    static Ref<TextBox> Create(
        std::wstring text = {},
        graphics::TextStyle style = {}) noexcept;

    const std::wstring& Text() const noexcept {
        return text_;
    }
    void SetText(std::wstring text) noexcept;

    void SetPlaceholder(std::wstring placeholder) noexcept;

    // Type for the value, the placeholder and the composition string. The
    // field keeps its 32 DIP height, so a larger size must still fit.
    void SetTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& TextStyle() const noexcept {
        return style_;
    }

    void SetOnSubmit(std::function<void()> handler) {
        submit_ = std::move(handler);
    }

    // Fires after the text changed through typing, editing, undo or SetText.
    // Handlers may read Text() but should not call SetText from inside.
    void SetOnTextChanged(std::function<void()> handler) {
        text_changed_ = std::move(handler);
    }

    std::wstring_view TypeName() const noexcept override {
        return L"TextBox";
    }

    // An enabled editor shows the text caret pointer; a disabled one does not.
    CursorType Cursor() const noexcept override;

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerDown(Point point) noexcept override;
    bool IsFocusable() const noexcept override;
    bool WantsCaretBlink() const noexcept override;
    void OnCaretBlink() noexcept override;
    void OnFocusChanged(bool focused) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnChar(wchar_t character) noexcept override;
    void OnPointerMove(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    void OnImeStart() noexcept override;
    void OnImeComposition(std::wstring_view text) noexcept override;
    void OnImeResult(std::wstring_view text) noexcept override;
    void OnImeEnd() noexcept override;
    Point ImeCaretPoint() const noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    std::wstring AccessibilityValue() const override;
    bool SetAccessibilityValue(std::wstring_view value) override;
    bool HasAccessibilityValue() const noexcept override;
    bool HasAccessibilityText() const noexcept override;
    std::wstring AccessibilityText() const override;
    int AccessibilitySelectionStart() const noexcept override;
    int AccessibilitySelectionEnd() const noexcept override;
    bool SetAccessibilitySelection(int start, int end) override;
    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(std::wstring_view name, const PropertyValue& value) noexcept override;

private:
    struct EditState {
        std::wstring text;
        std::size_t caret = 0;
        std::size_t anchor = 0;
    };

    TextBox() noexcept = default;

    void RebuildRun() noexcept;
    void RebuildPlaceholder() noexcept;
    void RebuildCompositionRun() noexcept;
    void ClearComposition() noexcept;
    void DropSelection() noexcept;
    void MoveCaret(std::size_t position, bool extend) noexcept;
    void EnsureCaretVisible() noexcept;
    void RecordEdit() noexcept;
    void ApplyEditState(const EditState& state) noexcept;
    void Undo() noexcept;
    void Redo() noexcept;
    std::size_t SelectionStart() const noexcept;
    std::size_t SelectionEnd() const noexcept;
    bool HasSelection() const noexcept;

    void NotifyTextChanged() noexcept;

    std::wstring text_;
    std::wstring placeholder_;
    std::wstring composition_;
    graphics::TextStyle style_;
    std::unique_ptr<graphics::TextRun> run_;
    std::unique_ptr<graphics::TextRun> placeholder_run_;
    std::unique_ptr<graphics::TextRun> composition_run_;
    std::function<void()> submit_;
    std::function<void()> text_changed_;
    std::vector<EditState> undo_stack_;
    std::vector<EditState> redo_stack_;
    std::size_t caret_ = 0;
    std::size_t anchor_ = 0;
    float scroll_x_ = 0.0f;
    bool hovered_ = false;
    bool dragging_ = false;
    bool composing_ = false;
    bool caret_visible_ = true;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_TEXT_BOX_H_
