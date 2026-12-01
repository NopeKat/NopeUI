// Covers the editing half of TextBox: pointer placement, the selection keys,
// clipboard shortcuts, IME composition and the disabled guards. The keyboard
// state is faked through SetKeyboardState so no real key is pressed.

#include "../test_check.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include "nopeui/controls/text_box.h"

namespace {

// Sets one modifier in this thread's key table and puts it back afterwards.
class ModifierScope {
public:
    explicit ModifierScope(int key) : key_(key) {
        ::GetKeyboardState(saved_);
        BYTE state[256] = {};
        for (int index = 0; index < 256; ++index) {
            state[index] = saved_[index];
        }
        state[key_] = 0x80;
        ::SetKeyboardState(state);
    }

    ~ModifierScope() {
        ::SetKeyboardState(saved_);
    }

private:
    int key_ = 0;
    BYTE saved_[256] = {};
};

}  // namespace

int main() {
    auto box = nopeui::TextBox::Create();
    nopeui::Element* element = box.Get();

    // A disabled box ignores the pointer, the keys and the characters.
    element->SetEnabled(false);
    element->OnPointerDown(nopeui::Point{4.0f, 4.0f});
    NOPEUI_CHECK(!element->OnKeyDown(VK_BACK));
    NOPEUI_CHECK(!element->OnChar(L'a'));
    element->SetEnabled(true);

    // An empty box has no text run, so a click only parks the caret.
    box->SetText(L"");
    element->OnPointerDown(nopeui::Point{6.0f, 6.0f});
    element->OnPointerMove(nopeui::Point{12.0f, 6.0f});
    element->OnPointerUp(nopeui::Point{12.0f, 6.0f});

    box->SetText(L"hello world");
    box->Measure(nopeui::Size{400.0f, 40.0f});
    box->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 40.0f});

    // Hover paints nothing special but must stay safe.
    element->OnPointerEnter();
    element->OnPointerLeave();

    // A click places the caret, a drag moves it and release ends the drag.
    element->OnPointerDown(nopeui::Point{40.0f, 12.0f});
    NOPEUI_CHECK(element->AccessibilitySelectionStart() > 0);
    element->OnPointerMove(nopeui::Point{80.0f, 12.0f});
    NOPEUI_CHECK(element->AccessibilitySelectionStart() > 2);
    element->OnPointerUp(nopeui::Point{80.0f, 12.0f});

    // Ctrl+A selects everything.
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('A'));
    }
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 0);
    NOPEUI_CHECK(element->AccessibilitySelectionEnd() == box->Text().size());

    // Copy and cut both take the selection; cut also removes it.
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('C'));
        NOPEUI_CHECK(element->OnKeyDown('X'));
    }
    NOPEUI_CHECK(box->Text().empty());
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 0);

    // Paste inserts whatever the clipboard holds; an empty clipboard is fine.
    box->SetText(L"paste");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('V'));
        // Ctrl+Z is now the undo shortcut and must be consumed.
        NOPEUI_CHECK(element->OnKeyDown('Z'));
    }
    NOPEUI_CHECK(!box->Text().empty());

    // Typing replaces a selection instead of appending to it.
    box->SetText(L"alpha");
    NOPEUI_CHECK(element->SetAccessibilitySelection(1, 3));
    NOPEUI_CHECK(element->OnChar(L'X'));
    NOPEUI_CHECK(box->Text() == L"aXha");

    // Backspace and Delete drop a selection when there is one.
    NOPEUI_CHECK(element->SetAccessibilitySelection(1, 2));
    NOPEUI_CHECK(element->OnKeyDown(VK_BACK));
    NOPEUI_CHECK(box->Text() == L"aha");
    NOPEUI_CHECK(element->SetAccessibilitySelection(0, 2));
    NOPEUI_CHECK(element->OnKeyDown(VK_DELETE));
    NOPEUI_CHECK(box->Text() == L"a");

    // Arrows collapse the selection before they step.
    box->SetText(L"abcdef");
    NOPEUI_CHECK(element->SetAccessibilitySelection(2, 4));
    // Without shift the arrow collapses the selection to its near edge.
    NOPEUI_CHECK(element->OnKeyDown(VK_LEFT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 2);
    NOPEUI_CHECK(element->AccessibilitySelectionEnd() == 2);
    NOPEUI_CHECK(element->SetAccessibilitySelection(1, 3));
    NOPEUI_CHECK(element->OnKeyDown(VK_RIGHT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 3);

    // Home, End and a submit callback on Enter.
    NOPEUI_CHECK(element->OnKeyDown(VK_HOME));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 0);
    NOPEUI_CHECK(element->OnKeyDown(VK_END));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 6);

    int submits = 0;
    box->SetOnSubmit([&submits] { ++submits; });
    NOPEUI_CHECK(element->OnKeyDown(VK_RETURN));
    NOPEUI_CHECK(submits == 1);

    // Control characters never reach the text.
    NOPEUI_CHECK(!element->OnChar(0x1F));
    NOPEUI_CHECK(!element->OnChar(0x7F));

    // IME: a composition replaces a selection, an empty update clears it, and
    // the result is committed at the caret.
    box->SetText(L"ime");
    NOPEUI_CHECK(element->SetAccessibilitySelection(0, 3));
    element->OnImeStart();
    element->OnImeComposition(L"");
    // Starting a composition clears the selection first.
    element->OnImeComposition(L"ni");
    NOPEUI_CHECK(box->Text().empty());
    element->OnImeResult(L"ni");
    NOPEUI_CHECK(box->Text() == L"ni");
    element->OnImeResult(L"");
    element->OnImeEnd();
    NOPEUI_CHECK(box->Text() == L"ni");

    // Undo and redo restore both the text and the caret. A fresh edit drops
    // the redo branch, and SetText starts a new history.
    box->SetText(L"abc");
    NOPEUI_CHECK(element->OnChar(L'd'));
    NOPEUI_CHECK(box->Text() == L"abcd");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Z'));
    }
    NOPEUI_CHECK(box->Text() == L"abc");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Y'));
    }
    NOPEUI_CHECK(box->Text() == L"abcd");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Z'));
    }
    NOPEUI_CHECK(element->OnChar(L'X'));
    NOPEUI_CHECK(box->Text() == L"abcX");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Y'));
    }
    NOPEUI_CHECK(box->Text() == L"abcX");
    NOPEUI_CHECK(element->OnKeyDown(VK_BACK));
    NOPEUI_CHECK(box->Text() == L"abc");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Z'));
    }
    NOPEUI_CHECK(box->Text() == L"abcX");
    box->SetText(L"fresh");
    {
        ModifierScope control(VK_CONTROL);
        NOPEUI_CHECK(element->OnKeyDown('Z'));
    }
    NOPEUI_CHECK(box->Text() == L"fresh");

    // Caret blink is driven by the host timer but never repaints unfocused.
    element->SetFocused(true);
    NOPEUI_CHECK(element->WantsCaretBlink());
    element->OnCaretBlink();
    element->OnCaretBlink();
    element->OnFocusChanged(true);
    element->SetFocused(false);
    NOPEUI_CHECK(!element->WantsCaretBlink());
    element->OnCaretBlink();

    // The box takes focus only while it is enabled.
    NOPEUI_CHECK(element->IsFocusable());
    element->SetEnabled(false);
    NOPEUI_CHECK(!element->IsFocusable());
    element->SetEnabled(true);

    return 0;
}
