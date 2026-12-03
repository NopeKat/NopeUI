#include "../test_check.h"

#include <string>

#include <Windows.h>

#include "nopeui/controls/text_box.h"

namespace {

const std::wstring kSurrogate =
    std::wstring(1, static_cast<wchar_t>(0xD83D)) +
    static_cast<wchar_t>(0xDE00);

}  // namespace

int main() {
    // The value, the placeholder and the field height follow one type style.
    {
        auto field = nopeui::TextBox::Create();
        field->SetPlaceholder(L"Search");
        field->Measure(nopeui::Size{300.0f, 100.0f});
        const float small_height = field->DesiredSize().height;
        nopeui::graphics::TextStyle style;
        style.size = 24.0f;
        field->SetTextStyle(style);
        NOPEUI_CHECK(field->TextStyle().size == 24.0f);
        field->Measure(nopeui::Size{300.0f, 100.0f});
        NOPEUI_CHECK(field->DesiredSize().height > small_height);
        NOPEUI_CHECK(field->DesiredSize().height >= 40.0f);
    }

    auto text = nopeui::TextBox::Create();
    nopeui::Element* element = text.Get();

    // An enabled editor shows the text caret pointer; a disabled one does not.
    NOPEUI_CHECK(element->Cursor() == nopeui::CursorType::Text);
    element->SetEnabled(false);
    NOPEUI_CHECK(element->Cursor() == nopeui::CursorType::Arrow);
    element->SetEnabled(true);

    // Backspace at the end removes the whole surrogate pair, not one half.
    text->SetText(kSurrogate);
    NOPEUI_CHECK(text->Text().size() == 2);
    NOPEUI_CHECK(element->OnKeyDown(VK_BACK));
    NOPEUI_CHECK(text->Text().empty());

    // Delete removes a pair at the caret without leaving a lone surrogate.
    text->SetText(kSurrogate + L"B");
    NOPEUI_CHECK(element->SetAccessibilitySelection(0, 0));
    NOPEUI_CHECK(element->OnKeyDown(VK_DELETE));
    NOPEUI_CHECK(text->Text() == L"B");

    // Left and right steps cross the pair as one character.
    text->SetText(L"A" + kSurrogate + L"B");
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 4);
    NOPEUI_CHECK(element->OnKeyDown(VK_LEFT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 3);
    NOPEUI_CHECK(element->OnKeyDown(VK_LEFT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 1);
    NOPEUI_CHECK(element->OnKeyDown(VK_RIGHT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 3);
    NOPEUI_CHECK(element->OnKeyDown(VK_RIGHT));
    NOPEUI_CHECK(element->AccessibilitySelectionStart() == 4);

    // Edits, including programmatic ones, notify the text-changed handler once.
    int changes = 0;
    text->SetOnTextChanged([&changes] { ++changes; });
    text->SetText(L"abc");
    NOPEUI_CHECK(changes == 1);
    NOPEUI_CHECK(element->OnKeyDown(VK_BACK));
    NOPEUI_CHECK(changes == 2);

    return 0;
}
