#include "../test_check.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <uiautomationcoreapi.h>

#include <cmath>
#include <string>

#include "a11y/automation_internal.h"

#include "nopeui/a11y/automation.h"
#include "nopeui/base/geometry.h"
#include "nopeui/base/ref.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/layout/element.h"

namespace {

using nopeui::Element;

class TestHost final : public nopeui::AutomationHost {
public:
    HWND Handle() const noexcept override {
        return hwnd;
    }
    Element* ContentElement() const noexcept override {
        return content;
    }
    Element* FocusedElement() const noexcept override {
        return focused;
    }
    void FocusFromAccessibility(Element* element) noexcept override {
        focused = element;
    }

    HWND hwnd = nullptr;
    Element* content = nullptr;
    Element* focused = nullptr;
};

HWND CreateHostWindow() {
    static const wchar_t* const kClassName = L"NopeUI.A11y.TextHost";
    static ATOM atom = 0;
    if (atom == 0) {
        WNDCLASSEXW window_class{};
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = DefWindowProcW;
        window_class.hInstance = GetModuleHandleW(nullptr);
        window_class.lpszClassName = kClassName;
        atom = RegisterClassExW(&window_class);
    }
    return CreateWindowExW(
        0,
        kClassName,
        L"text host",
        WS_OVERLAPPEDWINDOW,
        0,
        0,
        400,
        300,
        nullptr,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr);
}

// The range stores UTF-16 offsets, so the tests read them back through the
// selection the range writes into the element.
std::wstring RangeText(ITextRangeProvider* range) {
    BSTR text = nullptr;
    if (range->GetText(-1, &text) != S_OK || text == nullptr) {
        return {};
    }
    std::wstring result(text, SysStringLen(text));
    SysFreeString(text);
    return result;
}

bool SelectionIs(Element* element, int start, int end) {
    return element->AccessibilitySelectionStart() == start &&
        element->AccessibilitySelectionEnd() == end;
}

}  // namespace

int main() {
    TestHost host;
    host.hwnd = CreateHostWindow();
    NOPEUI_CHECK(host.hwnd != nullptr);

    POINT origin{0, 0};
    NOPEUI_CHECK(ClientToScreen(host.hwnd, &origin) != FALSE);

    auto words = nopeui::TextBox::Create(L"alpha beta gamma");
    Element* words_element = words.Get();
    const std::wstring text = words_element->AccessibilityText();
    NOPEUI_CHECK(text == L"alpha beta gamma");

    // Clone copies the endpoints and matches the original.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(range != nullptr);
        NOPEUI_CHECK(range->Clone(nullptr) == E_INVALIDARG);

        ITextRangeProvider* copy = nullptr;
        NOPEUI_CHECK(range->Clone(&copy) == S_OK);
        NOPEUI_CHECK(copy != nullptr);
        NOPEUI_CHECK(RangeText(copy) == text);

        BOOL equal = FALSE;
        NOPEUI_CHECK(range->Compare(nullptr, &equal) == E_INVALIDARG);
        NOPEUI_CHECK(range->Compare(copy, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->Compare(copy, &equal) == S_OK && equal == TRUE);

        copy->Release();
        range->Release();
    }

    // QueryInterface answers the range interface only.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(range->QueryInterface(__uuidof(ITextRangeProvider), nullptr) == E_INVALIDARG);
        void* object = nullptr;
        NOPEUI_CHECK(range->QueryInterface(__uuidof(ITextRangeProvider), &object) == S_OK);
        NOPEUI_CHECK(object == range);
        static_cast<ITextRangeProvider*>(object)->Release();
        object = nullptr;
        NOPEUI_CHECK(range->QueryInterface(__uuidof(IUnknown), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        static_cast<IUnknown*>(object)->Release();
        object = reinterpret_cast<void*>(range);
        NOPEUI_CHECK(range->QueryInterface(__uuidof(ITextProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(object == nullptr);
        range->Release();
    }

    // GetText honours the end offset and the length cap.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(range->GetText(-1, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(RangeText(range) == text);

        BSTR slice = nullptr;
        NOPEUI_CHECK(range->GetText(5, &slice) == S_OK);
        NOPEUI_CHECK(std::wstring(slice, SysStringLen(slice)) == L"alpha");
        SysFreeString(slice);

        slice = nullptr;
        NOPEUI_CHECK(range->GetText(0, &slice) == S_OK);
        NOPEUI_CHECK(slice == nullptr || SysStringLen(slice) == 0);
        SysFreeString(slice);

        // A range past the end still stops at the last code unit.
        NOPEUI_CHECK(range->GetText(200, &slice) == S_OK);
        NOPEUI_CHECK(std::wstring(slice, SysStringLen(slice)) == text);
        SysFreeString(slice);
        range->Release();
    }

    // A collapsed range expands to the unit around it.
    {
        auto other = nopeui::TextBox::Create(L"alpha beta gamma");
        other->SetText(text);
        Element* other_element = other.Get();
        other_element->SetAccessibilitySelection(7, 7);
        ITextRangeProvider* word =
            nopeui::detail_automation::MakeSelectionRange(&host, other_element);
        NOPEUI_CHECK(word != nullptr);
        NOPEUI_CHECK(RangeText(word).empty());
        NOPEUI_CHECK(word->ExpandToEnclosingUnit(TextUnit_Word) == S_OK);
        NOPEUI_CHECK(RangeText(word) == L"beta");

        other_element->SetAccessibilitySelection(2, 2);
        ITextRangeProvider* character =
            nopeui::detail_automation::MakeSelectionRange(&host, other_element);
        NOPEUI_CHECK(character->ExpandToEnclosingUnit(TextUnit_Character) == S_OK);
        NOPEUI_CHECK(RangeText(character) == L"p");
        character->Release();

        // A collapsed range on whitespace keeps its width for the word unit.
        other_element->SetAccessibilitySelection(5, 5);
        ITextRangeProvider* space =
            nopeui::detail_automation::MakeSelectionRange(&host, other_element);
        NOPEUI_CHECK(space->ExpandToEnclosingUnit(TextUnit_Word) == S_OK);
        NOPEUI_CHECK(RangeText(space).empty());
        space->Release();

        // The block units take the whole document.
        other_element->SetAccessibilitySelection(3, 4);
        for (TextUnit unit : {TextUnit_Document, TextUnit_Page, TextUnit_Format}) {
            ITextRangeProvider* whole =
                nopeui::detail_automation::MakeSelectionRange(&host, other_element);
            NOPEUI_CHECK(whole->ExpandToEnclosingUnit(unit) == S_OK);
            NOPEUI_CHECK(RangeText(whole) == text);
            whole->Release();
        }

        // A collapsed range at the end has no character to take.
        other_element->SetAccessibilitySelection(16, 16);
        ITextRangeProvider* tail =
            nopeui::detail_automation::MakeSelectionRange(&host, other_element);
        NOPEUI_CHECK(tail->ExpandToEnclosingUnit(TextUnit_Character) == S_OK);
        NOPEUI_CHECK(RangeText(tail).empty());
        tail->Release();

        word->Release();
    }

    // FindText walks forward and backward inside the range.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(range->FindText(nullptr, FALSE, FALSE, nullptr) == E_INVALIDARG);

        ITextRangeProvider* found = reinterpret_cast<ITextRangeProvider*>(1);
        NOPEUI_CHECK(range->FindText(nullptr, FALSE, FALSE, &found) == S_FALSE);
        NOPEUI_CHECK(found == nullptr);

        BSTR empty = SysAllocString(L"");
        NOPEUI_CHECK(range->FindText(empty, FALSE, FALSE, &found) == S_FALSE);
        SysFreeString(empty);

        BSTR needle = SysAllocString(L"beta");
        NOPEUI_CHECK(range->FindText(needle, FALSE, FALSE, &found) == S_OK);
        NOPEUI_CHECK(found != nullptr);
        NOPEUI_CHECK(RangeText(found) == L"beta");
        found->Release();

        found = nullptr;
        NOPEUI_CHECK(range->FindText(needle, TRUE, FALSE, &found) == S_OK);
        NOPEUI_CHECK(found != nullptr);
        NOPEUI_CHECK(RangeText(found) == L"beta");
        found->Release();

        BSTR upper = SysAllocString(L"GAMMA");
        found = nullptr;
        NOPEUI_CHECK(range->FindText(upper, FALSE, FALSE, &found) == S_FALSE);
        NOPEUI_CHECK(found == nullptr);
        NOPEUI_CHECK(range->FindText(upper, FALSE, TRUE, &found) == S_OK);
        NOPEUI_CHECK(found != nullptr);
        NOPEUI_CHECK(RangeText(found) == L"gamma");
        found->Release();
        SysFreeString(upper);

        BSTR missing = SysAllocString(L"zebra");
        found = reinterpret_cast<ITextRangeProvider*>(1);
        NOPEUI_CHECK(range->FindText(missing, FALSE, FALSE, &found) == S_FALSE);
        NOPEUI_CHECK(found == nullptr);
        SysFreeString(missing);
        SysFreeString(needle);

        // A range that ends before the word cannot find it.
        ITextRangeProvider* narrow = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(narrow->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Character, -10, nullptr) == E_INVALIDARG);
        int moved = 0;
        NOPEUI_CHECK(narrow->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Character, -10, &moved) == S_OK);
        NOPEUI_CHECK(moved == -10);
        found = reinterpret_cast<ITextRangeProvider*>(1);
        BSTR beta = SysAllocString(L"beta");
        NOPEUI_CHECK(narrow->FindText(beta, FALSE, FALSE, &found) == S_FALSE);
        NOPEUI_CHECK(found == nullptr);
        SysFreeString(beta);
        narrow->Release();

        range->Release();
    }

    // Move shifts the whole range and reports the units that moved.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        int moved = 0;
        NOPEUI_CHECK(range->Move(TextUnit_Character, 3, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->Move(TextUnit_Character, 3, &moved) == S_OK);
        NOPEUI_CHECK(moved == 3);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 3, 16));

        NOPEUI_CHECK(range->Move(TextUnit_Character, -2, &moved) == S_OK);
        NOPEUI_CHECK(moved == -2);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 1, 14));

        // Moving past the ends stops at the edge and reports what happened.
        NOPEUI_CHECK(range->Move(TextUnit_Character, -100, &moved) == S_OK);
        NOPEUI_CHECK(moved == -1);
        NOPEUI_CHECK(range->Move(TextUnit_Character, 100, &moved) == S_OK);
        NOPEUI_CHECK(moved == 16);

        // A word move reports the words moved and shifts the offsets by the
        // characters those words span; the boundary jump lives in
        // ExpandToEnclosingUnit instead.
        ITextRangeProvider* start = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(start->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Character, -16, &moved) == S_OK);
        NOPEUI_CHECK(start->Move(TextUnit_Word, 1, &moved) == S_OK);
        NOPEUI_CHECK(moved == 1);
        NOPEUI_CHECK(start->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 6, 6));

        // Two words land on the last word, and one back returns to the middle.
        ITextRangeProvider* span = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        NOPEUI_CHECK(span->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Character, -16, &moved) == S_OK);
        NOPEUI_CHECK(span->Move(TextUnit_Word, 2, &moved) == S_OK);
        NOPEUI_CHECK(moved == 2);
        NOPEUI_CHECK(span->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 11, 11));

        NOPEUI_CHECK(span->Move(TextUnit_Word, -1, &moved) == S_OK);
        NOPEUI_CHECK(moved == -1);
        NOPEUI_CHECK(span->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 6, 6));

        // An endpoint word move spans the same characters.
        NOPEUI_CHECK(span->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Word, 1, &moved) == S_OK);
        NOPEUI_CHECK(moved == 1);
        NOPEUI_CHECK(span->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 6, 11));
        span->Release();

        // Units without a size report no movement.
        NOPEUI_CHECK(range->Move(TextUnit_Line, 1, &moved) == S_OK);
        NOPEUI_CHECK(moved == 0);
        start->Release();
        range->Release();
    }

    // MoveEndpointByUnit clamps the endpoints against each other.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        int moved = 0;
        NOPEUI_CHECK(range->MoveEndpointByUnit(
            TextPatternRangeEndpoint_Start, TextUnit_Character, 0, nullptr) == E_INVALIDARG);

        NOPEUI_CHECK(range->MoveEndpointByUnit(
            TextPatternRangeEndpoint_Start, TextUnit_Character, 4, &moved) == S_OK);
        NOPEUI_CHECK(moved == 4);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 4, 16));

        NOPEUI_CHECK(range->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Character, -6, &moved) == S_OK);
        NOPEUI_CHECK(moved == -6);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 4, 10));

        // Pushing the start past the end collapses the range on the end.
        NOPEUI_CHECK(range->MoveEndpointByUnit(
            TextPatternRangeEndpoint_Start, TextUnit_Character, 10, &moved) == S_OK);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 10, 10));

        // A word step moves the end to the next word boundary.
        NOPEUI_CHECK(range->MoveEndpointByUnit(
            TextPatternRangeEndpoint_End, TextUnit_Word, 1, &moved) == S_OK);
        NOPEUI_CHECK(moved == 1);
        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 10, 11));
        range->Release();
    }

    // MoveEndpointByRange copies one endpoint from another range.
    {
        ITextRangeProvider* whole = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        BSTR needle = SysAllocString(L"gamma");
        ITextRangeProvider* tail = nullptr;
        NOPEUI_CHECK(whole->FindText(needle, TRUE, FALSE, &tail) == S_OK);
        SysFreeString(needle);

        NOPEUI_CHECK(whole->MoveEndpointByRange(
            TextPatternRangeEndpoint_Start, nullptr, TextPatternRangeEndpoint_Start) == E_INVALIDARG);
        NOPEUI_CHECK(whole->MoveEndpointByRange(
            TextPatternRangeEndpoint_Start, tail, TextPatternRangeEndpoint_Start) == S_OK);
        NOPEUI_CHECK(whole->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 11, 16));

        NOPEUI_CHECK(whole->MoveEndpointByRange(
            TextPatternRangeEndpoint_End, tail, TextPatternRangeEndpoint_Start) == S_OK);
        NOPEUI_CHECK(whole->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 11, 11));

        // The start never passes the end.
        NOPEUI_CHECK(whole->MoveEndpointByRange(
            TextPatternRangeEndpoint_Start, tail, TextPatternRangeEndpoint_End) == S_OK);
        NOPEUI_CHECK(whole->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 11, 11));

        // The end never falls behind the start.
        NOPEUI_CHECK(whole->MoveEndpointByRange(
            TextPatternRangeEndpoint_End, tail, TextPatternRangeEndpoint_Start) == S_OK);
        NOPEUI_CHECK(whole->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 11, 11));

        tail->Release();
        whole->Release();
    }

    // CompareEndpoints orders the endpoints of two ranges.
    {
        ITextRangeProvider* whole = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        BSTR needle = SysAllocString(L"gamma");
        ITextRangeProvider* tail = nullptr;
        NOPEUI_CHECK(whole->FindText(needle, TRUE, FALSE, &tail) == S_OK);
        SysFreeString(needle);

        int comparison = 1;
        NOPEUI_CHECK(whole->CompareEndpoints(
            TextPatternRangeEndpoint_Start, nullptr, TextPatternRangeEndpoint_Start, &comparison) == E_INVALIDARG);
        NOPEUI_CHECK(whole->CompareEndpoints(
            TextPatternRangeEndpoint_Start, tail, TextPatternRangeEndpoint_Start, nullptr) == E_INVALIDARG);

        NOPEUI_CHECK(whole->CompareEndpoints(
            TextPatternRangeEndpoint_Start, tail, TextPatternRangeEndpoint_Start, &comparison) == S_OK);
        NOPEUI_CHECK(comparison == -1);
        NOPEUI_CHECK(whole->CompareEndpoints(
            TextPatternRangeEndpoint_End, tail, TextPatternRangeEndpoint_End, &comparison) == S_OK);
        NOPEUI_CHECK(comparison == 0);
        NOPEUI_CHECK(tail->CompareEndpoints(
            TextPatternRangeEndpoint_Start, whole, TextPatternRangeEndpoint_Start, &comparison) == S_OK);
        NOPEUI_CHECK(comparison == 1);

        // Ranges from different elements never compare equal.
        auto other = nopeui::TextBox::Create(text);
        ITextRangeProvider* foreign = nopeui::detail_automation::MakeDocumentRange(&host, other.Get());
        BOOL equal = TRUE;
        NOPEUI_CHECK(whole->Compare(foreign, &equal) == S_OK && equal == FALSE);
        foreign->Release();

        tail->Release();
        whole->Release();
    }

    // Attribute values come back empty; rectangles follow the element.
    {
        words_element->Arrange(nopeui::Rect{5.0f, 6.0f, 200.0f, 20.0f});
        const nopeui::Rect bounds = words_element->Bounds();

        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        VARIANT attribute;
        VariantInit(&attribute);
        NOPEUI_CHECK(range->GetAttributeValue(UIA_FontNameAttributeId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->GetAttributeValue(UIA_FontNameAttributeId, &attribute) == S_OK);
        NOPEUI_CHECK(attribute.vt == VT_EMPTY);
        VariantClear(&attribute);

        // An unknown attribute id is reported as not found, not as a failure.
        ITextRangeProvider* missing = nullptr;
        NOPEUI_CHECK(range->FindAttribute(UIA_FontNameAttributeId, attribute, FALSE, nullptr) == S_FALSE);
        NOPEUI_CHECK(range->FindAttribute(UIA_FontNameAttributeId, attribute, FALSE, &missing) == S_FALSE);
        NOPEUI_CHECK(missing == nullptr);

        NOPEUI_CHECK(range->GetBoundingRectangles(nullptr) == E_INVALIDARG);
        SAFEARRAY* rectangles = nullptr;
        NOPEUI_CHECK(range->GetBoundingRectangles(&rectangles) == S_OK);
        NOPEUI_CHECK(rectangles != nullptr);
        LONG index = 0;
        double coordinates[4] = {0.0, 0.0, 0.0, 0.0};
        for (LONG slot = 0; slot < 4; ++slot) {
            index = slot;
            NOPEUI_CHECK(SUCCEEDED(SafeArrayGetElement(rectangles, &index, &coordinates[slot])));
        }
        SafeArrayDestroy(rectangles);
        NOPEUI_CHECK(std::abs(coordinates[0] - (static_cast<double>(origin.x) + bounds.x)) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[1] - (static_cast<double>(origin.y) + bounds.y)) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[2] - bounds.width) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[3] - bounds.height) < 0.001);

        // The enclosing element is the element the range belongs to.
        NOPEUI_CHECK(range->GetEnclosingElement(nullptr) == E_INVALIDARG);
        IRawElementProviderSimple* enclosing = nullptr;
        NOPEUI_CHECK(range->GetEnclosingElement(&enclosing) == S_OK);
        NOPEUI_CHECK(enclosing != nullptr);
        VARIANT name;
        VariantInit(&name);
        NOPEUI_CHECK(enclosing->GetPropertyValue(UIA_NamePropertyId, &name) == S_OK);
        NOPEUI_CHECK(name.vt == VT_BSTR &&
            std::wstring(name.bstrVal, SysStringLen(name.bstrVal)) == words_element->AccessibilityName());
        VariantClear(&name);
        enclosing->Release();

        NOPEUI_CHECK(range->GetChildren(nullptr) == E_INVALIDARG);
        SAFEARRAY* children = reinterpret_cast<SAFEARRAY*>(1);
        NOPEUI_CHECK(range->GetChildren(&children) == S_OK);
        NOPEUI_CHECK(children == nullptr);

        range->Release();
    }

    // Select writes the range back into the element and respects its state.
    {
        BSTR needle = SysAllocString(L"beta");
        ITextRangeProvider* whole = nopeui::detail_automation::MakeDocumentRange(&host, words_element);
        ITextRangeProvider* range = nullptr;
        NOPEUI_CHECK(whole->FindText(needle, FALSE, FALSE, &range) == S_OK);
        SysFreeString(needle);

        NOPEUI_CHECK(range->Select() == S_OK);
        NOPEUI_CHECK(SelectionIs(words_element, 6, 10));

        words_element->SetEnabled(false);
        NOPEUI_CHECK(range->Select() == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(SelectionIs(words_element, 6, 10));
        words_element->SetEnabled(true);

        NOPEUI_CHECK(range->AddToSelection() == UIA_E_NOTSUPPORTED);
        NOPEUI_CHECK(range->RemoveFromSelection() == UIA_E_NOTSUPPORTED);

        range->Release();
        whole->Release();

        // An element without selection support reports it.
        auto caption = nopeui::Label::Create(L"Caption");
        ITextRangeProvider* label_range =
            nopeui::detail_automation::MakeDocumentRange(&host, caption.Get());
        NOPEUI_CHECK(label_range->Select() == UIA_E_NOTSUPPORTED);
        label_range->Release();
    }

    // ScrollIntoView asks the parent to bring the element into view.
    {
        auto panel = nopeui::StackPanel::Create(0.0f);
        auto child = nopeui::TextBox::Create(L"scroll me");
        Element* child_element = child.Get();
        panel->Add(child);
        NOPEUI_CHECK(child_element->Parent() == panel.Get());

        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, child_element);
        NOPEUI_CHECK(range->ScrollIntoView(TRUE) == S_OK);
        range->Release();

        // Without a parent the request is a no-op rather than a failure.
        auto loose = nopeui::TextBox::Create(L"loose");
        ITextRangeProvider* loose_range =
            nopeui::detail_automation::MakeDocumentRange(&host, loose.Get());
        NOPEUI_CHECK(loose_range->ScrollIntoView(FALSE) == S_OK);
        loose_range->Release();
    }

    // A selection range reflects what the element currently holds.
    {
        words_element->SetAccessibilitySelection(3, 7);
        ITextRangeProvider* range =
            nopeui::detail_automation::MakeSelectionRange(&host, words_element);
        NOPEUI_CHECK(range != nullptr);
        NOPEUI_CHECK(RangeText(range) == L"ha b");
        range->Release();
        words_element->SetAccessibilitySelection(0, 0);
    }

    // Ranges over a missing element stay empty and inert.
    {
        ITextRangeProvider* range = nopeui::detail_automation::MakeSelectionRange(&host, nullptr);
        NOPEUI_CHECK(range != nullptr);
        NOPEUI_CHECK(RangeText(range).empty());
        int moved = 0;
        NOPEUI_CHECK(range->Move(TextUnit_Character, 5, &moved) == S_OK);
        NOPEUI_CHECK(moved == 0);
        NOPEUI_CHECK(range->Select() == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(range->ScrollIntoView(TRUE) == S_OK);
        NOPEUI_CHECK(range->GetBoundingRectangles(nullptr) == E_INVALIDARG);
        SAFEARRAY* rectangles = nullptr;
        NOPEUI_CHECK(range->GetBoundingRectangles(&rectangles) == S_OK);
        NOPEUI_CHECK(rectangles != nullptr);
        SafeArrayDestroy(rectangles);
        range->Release();
    }

    NOPEUI_CHECK(DestroyWindow(host.hwnd) != FALSE);
    return 0;
}
