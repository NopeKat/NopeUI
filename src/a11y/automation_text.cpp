#include "nopeui/a11y/automation.h"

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

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/layout/element.h"

#include "automation_internal.h"

namespace nopeui {
namespace {
using namespace detail_automation;

bool IsWordCharacter(wchar_t character) noexcept {
    return character != L' ' && character != L'\t' &&
           character != L'\n' && character != L'\r';
}

int NextWordStart(const std::wstring& text, int position) noexcept {
    const int length = static_cast<int>(text.size());
    int index = std::clamp(position, 0, length);
    if (index < length && IsWordCharacter(text[static_cast<std::size_t>(index)])) {
        while (index < length &&
               IsWordCharacter(text[static_cast<std::size_t>(index)])) {
            ++index;
        }
    }
    while (index < length &&
           !IsWordCharacter(text[static_cast<std::size_t>(index)])) {
        ++index;
    }
    return index;
}

int PreviousWordStart(const std::wstring& text, int position) noexcept {
    int index = std::clamp(position, 0, static_cast<int>(text.size()));
    while (index > 0 && !IsWordCharacter(text[static_cast<std::size_t>(index - 1)])) {
        --index;
    }
    while (index > 0 && IsWordCharacter(text[static_cast<std::size_t>(index - 1)])) {
        --index;
    }
    return index;
}

// A move reports two numbers: the code units the offsets shift by and the
// units the caller reports back. A word move spans the whole word, so the
// two differ whenever a word is longer than one character.
struct TextMove {
    int offset = 0;
    int units = 0;
};

TextMove MoveText(
    const std::wstring& text,
    int position,
    TextUnit unit,
    int count) noexcept {
    const int length = static_cast<int>(text.size());
    int index = std::clamp(position, 0, length);
    TextMove move;
    if (unit == TextUnit_Character) {
        index = std::clamp(index + count, 0, length);
        move.offset = index - position;
        move.units = move.offset;
        return move;
    }
    if (unit != TextUnit_Word) {
        return move;
    }
    if (count > 0) {
        for (int step = 0; step < count; ++step) {
            const int next = NextWordStart(text, index);
            if (next == index) {
                break;
            }
            index = next;
            ++move.units;
        }
    } else if (count < 0) {
        for (int step = 0; step < -count; ++step) {
            const int previous = PreviousWordStart(text, index);
            if (previous == index) {
                break;
            }
            index = previous;
            --move.units;
        }
    }
    move.offset = index - position;
    return move;
}

class TextRangeProvider final : public ITextRangeProvider {
public:
    TextRangeProvider(AutomationHost* window, Element* element, int start, int end) noexcept
        : window_(window), element_(element), start_(start), end_(end) {
        Clamp();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(ITextRangeProvider) || iid == __uuidof(IUnknown)) {
            *object = this;
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(InterlockedIncrement(&references_));
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const LONG remaining = InterlockedDecrement(&references_);
        if (remaining == 0) {
            delete this;
        }
        return static_cast<ULONG>(remaining);
    }

    HRESULT STDMETHODCALLTYPE Clone(ITextRangeProvider** result) override {
        if (result == nullptr) {
            return E_INVALIDARG;
        }
        *result = new TextRangeProvider(window_, element_, start_, end_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Compare(ITextRangeProvider* range, BOOL* equal) override {
        if (range == nullptr || equal == nullptr) {
            return E_INVALIDARG;
        }
        const TextRangeProvider* other = dynamic_cast<TextRangeProvider*>(range);
        if (other == nullptr) {
            return E_INVALIDARG;
        }
        *equal = (other->element_ == element_ &&
                  other->start_ == start_ &&
                  other->end_ == end_)
            ? TRUE
            : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE CompareEndpoints(
        TextPatternRangeEndpoint endpoint,
        ITextRangeProvider* target_range,
        TextPatternRangeEndpoint target_endpoint,
        int* result) override {
        if (target_range == nullptr || result == nullptr) {
            return E_INVALIDARG;
        }
        const TextRangeProvider* other = dynamic_cast<TextRangeProvider*>(target_range);
        if (other == nullptr) {
            return E_INVALIDARG;
        }
        const int value = endpoint == TextPatternRangeEndpoint_Start ? start_ : end_;
        const int target = target_endpoint == TextPatternRangeEndpoint_Start
            ? other->start_
            : other->end_;
        *result = value < target ? -1 : (value > target ? 1 : 0);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit(TextUnit unit) override {
        const std::wstring text = CurrentText();
        const int length = static_cast<int>(text.size());
        switch (unit) {
            case TextUnit_Character:
                if (start_ == end_ && start_ < length) {
                    end_ = start_ + 1;
                }
                break;
            case TextUnit_Word:
                if (start_ == end_ && start_ < length &&
                    IsWordCharacter(text[static_cast<std::size_t>(start_)])) {
                    while (start_ > 0 &&
                           IsWordCharacter(text[static_cast<std::size_t>(start_ - 1)])) {
                        --start_;
                    }
                    while (end_ < length &&
                           IsWordCharacter(text[static_cast<std::size_t>(end_)])) {
                        ++end_;
                    }
                }
                break;
            case TextUnit_Line:
            case TextUnit_Paragraph:
            case TextUnit_Page:
            case TextUnit_Document:
            case TextUnit_Format:
                start_ = 0;
                end_ = length;
                break;
            default:
                break;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE FindAttribute(
        TEXTATTRIBUTEID,
        VARIANT,
        BOOL,
        ITextRangeProvider** result) override {
        if (result != nullptr) {
            *result = nullptr;
        }
        return S_FALSE;
    }

    HRESULT STDMETHODCALLTYPE FindText(
        BSTR text,
        BOOL backward,
        BOOL ignore_case,
        ITextRangeProvider** result) override {
        if (result == nullptr) {
            return E_INVALIDARG;
        }
        *result = nullptr;
        if (text == nullptr || text[0] == L'\0') {
            return S_FALSE;
        }
        std::wstring needle(text, SysStringLen(text));
        std::wstring haystack = CurrentText();
        if (ignore_case != FALSE) {
            needle = ToLower(needle);
            haystack = ToLower(haystack);
        }
        int found = -1;
        const int needle_length = static_cast<int>(needle.size());
        if (backward == FALSE) {
            for (int index = start_; index + needle_length <= end_; ++index) {
                if (haystack.compare(
                        static_cast<std::size_t>(index),
                        static_cast<std::size_t>(needle_length),
                        needle) == 0) {
                    found = index;
                    break;
                }
            }
        } else {
            for (int index = end_ - needle_length; index >= start_; --index) {
                if (haystack.compare(
                        static_cast<std::size_t>(index),
                        static_cast<std::size_t>(needle_length),
                        needle) == 0) {
                    found = index;
                    break;
                }
            }
        }
        if (found < 0) {
            return S_FALSE;
        }
        *result = new TextRangeProvider(
            window_,
            element_,
            found,
            found + needle_length);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetAttributeValue(
        TEXTATTRIBUTEID,
        VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        VariantInit(value);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetBoundingRectangles(SAFEARRAY** rectangles) override {
        if (rectangles == nullptr) {
            return E_INVALIDARG;
        }
        *rectangles = SafeArrayCreateVector(VT_R8, 0, 4);
        if (*rectangles == nullptr) {
            return E_OUTOFMEMORY;
        }
        UiaRect bounds{};
        if (!ElementScreenRect(window_, element_, &bounds)) {
            return S_OK;
        }
        double values[4] = {bounds.left, bounds.top, bounds.width, bounds.height};
        for (LONG index = 0; index < 4; ++index) {
            if (FAILED(SafeArrayPutElement(*rectangles, &index, &values[index]))) {
                SafeArrayDestroy(*rectangles);
                *rectangles = nullptr;
                return E_FAIL;
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEnclosingElement(
        IRawElementProviderSimple** result) override {
        if (result == nullptr) {
            return E_INVALIDARG;
        }
        *result = nullptr;
        IRawElementProviderFragment* fragment = MakeElementProvider(
            window_,
            element_,
            nullptr);
        if (fragment == nullptr) {
            return S_OK;
        }
        fragment->QueryInterface(
            __uuidof(IRawElementProviderSimple),
            reinterpret_cast<void**>(result));
        fragment->Release();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetText(int max_length, BSTR* result) override {
        if (result == nullptr) {
            return E_INVALIDARG;
        }
        std::wstring text = CurrentText();
        const int length = end_ - start_;
        int count = length;
        if (max_length >= 0 && max_length < count) {
            count = max_length;
        }
        const std::wstring slice = text.substr(
            static_cast<std::size_t>(start_),
            static_cast<std::size_t>(count));
        *result = SysAllocStringLen(
            slice.c_str(),
            static_cast<UINT>(slice.size()));
        return *result != nullptr || slice.empty() ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE Move(TextUnit unit, int count, int* moved) override {
        if (moved == nullptr) {
            return E_INVALIDARG;
        }
        const std::wstring text = CurrentText();
        const TextMove move = MoveText(text, start_, unit, count);
        if (move.offset != 0) {
            start_ += move.offset;
            end_ += move.offset;
            Clamp();
        }
        *moved = move.units;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE MoveEndpointByUnit(
        TextPatternRangeEndpoint endpoint,
        TextUnit unit,
        int count,
        int* moved) override {
        if (moved == nullptr) {
            return E_INVALIDARG;
        }
        const std::wstring text = CurrentText();
        int* position = endpoint == TextPatternRangeEndpoint_Start ? &start_ : &end_;
        const TextMove move = MoveText(text, *position, unit, count);
        *position += move.offset;
        if (start_ > end_) {
            start_ = end_;
        }
        Clamp();
        *moved = move.units;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE MoveEndpointByRange(
        TextPatternRangeEndpoint endpoint,
        ITextRangeProvider* target_range,
        TextPatternRangeEndpoint target_endpoint) override {
        if (target_range == nullptr) {
            return E_INVALIDARG;
        }
        const TextRangeProvider* other = dynamic_cast<TextRangeProvider*>(target_range);
        if (other == nullptr) {
            return E_INVALIDARG;
        }
        if (endpoint == TextPatternRangeEndpoint_Start) {
            start_ = target_endpoint == TextPatternRangeEndpoint_Start
                ? other->start_
                : other->end_;
            if (start_ > end_) {
                start_ = end_;
            }
        } else {
            end_ = target_endpoint == TextPatternRangeEndpoint_Start
                ? other->start_
                : other->end_;
            if (end_ < start_) {
                end_ = start_;
            }
        }
        Clamp();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        if (element_ == nullptr || !element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        return element_->SetAccessibilitySelection(start_, end_)
            ? S_OK
            : UIA_E_NOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        return UIA_E_NOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        return UIA_E_NOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE ScrollIntoView(BOOL) override {
        if (element_ != nullptr && element_->Parent() != nullptr) {
            element_->Parent()->BringChildIntoView(element_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetChildren(SAFEARRAY** children) override {
        if (children == nullptr) {
            return E_INVALIDARG;
        }
        *children = nullptr;
        return S_OK;
    }

    int Start() const noexcept {
        return start_;
    }

    int End() const noexcept {
        return end_;
    }

private:
    void Clamp() noexcept {
        const int length = element_ != nullptr
            ? static_cast<int>(element_->AccessibilityText().size())
            : 0;
        start_ = std::clamp(start_, 0, length);
        end_ = std::clamp(end_, 0, length);
        if (start_ > end_) {
            start_ = end_;
        }
    }

    std::wstring CurrentText() const {
        return element_ != nullptr ? element_->AccessibilityText() : std::wstring{};
    }

    static std::wstring ToLower(std::wstring text) {
        for (wchar_t& character : text) {
            character = static_cast<wchar_t>(towlower(character));
        }
        return text;
    }

    LONG references_ = 1;
    AutomationHost* window_ = nullptr;
    Element* element_ = nullptr;
    int start_ = 0;
    int end_ = 0;
};

}  // namespace

namespace detail_automation {

ITextRangeProvider* MakeDocumentRange(AutomationHost* window, Element* element) {
    const int length = element != nullptr
        ? static_cast<int>(element->AccessibilityText().size())
        : 0;
    return new TextRangeProvider(window, element, 0, length);
}

ITextRangeProvider* MakeSelectionRange(AutomationHost* window, Element* element) {
    return new TextRangeProvider(
        window,
        element,
        element != nullptr ? element->AccessibilitySelectionStart() : 0,
        element != nullptr ? element->AccessibilitySelectionEnd() : 0);
}

SAFEARRAY* MakeRangeArray(ITextRangeProvider* range) {
    SAFEARRAY* array = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
    if (array == nullptr) {
        range->Release();
        return nullptr;
    }
    LONG index = 0;
    const HRESULT result = SafeArrayPutElement(
        array,
        &index,
        reinterpret_cast<void*>(range));
    range->Release();
    if (FAILED(result)) {
        SafeArrayDestroy(array);
        return nullptr;
    }
    return array;
}

}  // namespace detail_automation

}  // namespace nopeui
