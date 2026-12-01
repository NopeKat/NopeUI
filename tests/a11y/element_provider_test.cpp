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
#include <cstdint>
#include <string>
#include <vector>

#include "a11y/automation_internal.h"

#include "nopeui/a11y/automation.h"
#include "nopeui/base/accessibility.h"
#include "nopeui/base/geometry.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/layout/element.h"

namespace {

using nopeui::AccessibleRole;
using nopeui::Element;

// The providers only need a handle, the content root and the focus owner, so
// the test supplies a plain invisible window instead of the real host class.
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

// Element with every accessibility knob exposed, so the provider mapping can
// be checked for roles and patterns that no shipped control produces.
class StubElement final : public Element {
public:
    static nopeui::Ref<StubElement> Create() {
        return nopeui::Ref<StubElement>(new StubElement());
    }

    std::wstring_view TypeName() const noexcept override {
        return L"Stub";
    }
    AccessibleRole AccessibilityRole() const noexcept override {
        return role;
    }
    std::wstring AccessibilityName() const override {
        return name;
    }

    bool HasAccessibilityInvoke() const noexcept override {
        return invoke;
    }
    void InvokeAccessibility() noexcept override {
        ++invoked;
    }

    bool HasAccessibilityToggle() const noexcept override {
        return toggle;
    }
    bool AccessibilityToggleOn() const noexcept override {
        return toggle_on;
    }
    void ToggleAccessibility() noexcept override {
        toggle_on = !toggle_on;
    }

    bool HasAccessibilitySelectionItem() const noexcept override {
        return selection_item;
    }
    bool AccessibilityIsSelected() const noexcept override {
        return selection_selected;
    }
    void SelectAccessibility() noexcept override {
        ++select_calls;
        selection_selected = true;
    }
    void AddToAccessibilitySelection() noexcept override {
        ++add_calls;
        selection_selected = true;
    }
    void RemoveFromAccessibilitySelection() noexcept override {
        ++remove_calls;
        selection_selected = false;
    }
    Element* AccessibilitySelectionContainer() noexcept override {
        return selection_container;
    }

    bool HasAccessibilitySelection() const noexcept override {
        return selection;
    }
    bool AccessibilityCanSelectMultiple() const noexcept override {
        return selection_multiple;
    }
    bool AccessibilityIsSelectionRequired() const noexcept override {
        return selection_required;
    }
    void CollectAccessibilitySelection(std::vector<Element*>& elements) noexcept override {
        elements.insert(
            elements.end(), selection_items.begin(), selection_items.end());
    }

    bool HasAccessibilityValue() const noexcept override {
        return has_value;
    }
    std::wstring AccessibilityValue() const override {
        return value_text;
    }
    bool SetAccessibilityValue(std::wstring_view text) override {
        value_text.assign(text);
        return value_accepts;
    }

    bool HasAccessibilityRange() const noexcept override {
        return range;
    }
    double AccessibilityRangeValue() const noexcept override {
        return range_value;
    }
    double AccessibilityRangeMinimum() const noexcept override {
        return range_minimum;
    }
    double AccessibilityRangeMaximum() const noexcept override {
        return range_maximum;
    }
    double AccessibilityRangeSmallChange() const noexcept override {
        return range_small;
    }
    double AccessibilityRangeLargeChange() const noexcept override {
        return range_large;
    }
    bool IsAccessibilityRangeReadOnly() const noexcept override {
        return range_read_only;
    }
    bool SetAccessibilityRangeValue(double number) override {
        range_value = number;
        return range_accepts;
    }

    bool HasAccessibilityScroll() const noexcept override {
        return scroll;
    }
    bool AccessibilityHorizontallyScrollable() const noexcept override {
        return horizontally_scrollable;
    }
    bool AccessibilityVerticallyScrollable() const noexcept override {
        return vertically_scrollable;
    }
    double AccessibilityHorizontalScrollPercent() const noexcept override {
        return horizontal_percent;
    }
    double AccessibilityVerticalScrollPercent() const noexcept override {
        return vertical_percent;
    }
    double AccessibilityHorizontalViewSize() const noexcept override {
        return horizontal_view;
    }
    double AccessibilityVerticalViewSize() const noexcept override {
        return vertical_view;
    }
    bool SetAccessibilityScrollPercent(double horizontal, double vertical) noexcept override {
        requested_percent_h = horizontal;
        requested_percent_v = vertical;
        return scroll;
    }
    bool ScrollAccessibilityHorizontal(double delta) noexcept override {
        scrolled_h += delta;
        return true;
    }
    bool ScrollAccessibilityVertical(double delta) noexcept override {
        scrolled_v += delta;
        return true;
    }

    AccessibleRole role = AccessibleRole::Pane;
    std::wstring name = L"Stub";
    bool invoke = false;
    int invoked = 0;
    bool toggle = false;
    bool toggle_on = false;
    bool selection_item = false;
    bool selection_selected = false;
    int select_calls = 0;
    int add_calls = 0;
    int remove_calls = 0;
    Element* selection_container = nullptr;
    bool selection = false;
    bool selection_multiple = false;
    bool selection_required = false;
    std::vector<Element*> selection_items;
    bool has_value = false;
    bool value_accepts = true;
    std::wstring value_text = L"stub";
    bool range = false;
    bool range_read_only = false;
    bool range_accepts = true;
    double range_value = 0.0;
    double range_minimum = 0.0;
    double range_maximum = 100.0;
    double range_small = 1.0;
    double range_large = 10.0;
    bool scroll = false;
    bool horizontally_scrollable = true;
    bool vertically_scrollable = false;
    double horizontal_percent = 0.0;
    double vertical_percent = 50.0;
    double horizontal_view = 40.0;
    double vertical_view = 25.0;
    double requested_percent_h = -1.0;
    double requested_percent_v = -1.0;
    double scrolled_h = 0.0;
    double scrolled_v = 0.0;

protected:
    nopeui::Size MeasureOverride(nopeui::Size) noexcept override {
        return nopeui::Size{100.0f, 20.0f};
    }
    void PaintContent(ID2D1RenderTarget*) noexcept override {}

private:
    StubElement() noexcept = default;
};

// Fragment root handed to the element providers, so the parent-of-root and
// fragment-root paths can be checked without a real window provider. The three
// automation interfaces are independent, so the stub implements each of them.
class StubRoot final : public IRawElementProviderSimple,
                       public IRawElementProviderFragment,
                       public IRawElementProviderFragmentRoot {
public:
    static StubRoot* Create() {
        return new StubRoot();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (iid == __uuidof(IRawElementProviderFragmentRoot)) {
            *object = static_cast<IRawElementProviderFragmentRoot*>(this);
        } else if (iid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (iid == __uuidof(IUnknown)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        }
        if (*object == nullptr) {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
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

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID, VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        VariantInit(value);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection, IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = nullptr;
        return S_FALSE;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr) {
            return E_INVALIDARG;
        }
        *rect = UiaRect{};
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = this;
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(
        double,
        double,
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

private:
    StubRoot() noexcept = default;

    LONG references_ = 1;
};

// Invisible window: ClientToScreen and GetClientRect are the only host calls
// the provider makes, so no message loop or rendering is involved.
HWND CreateHostWindow() {
    static const wchar_t* const kClassName = L"NopeUI.A11y.TestHost";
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
        L"a11y host",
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

IRawElementProviderSimple* SimpleOf(IRawElementProviderFragment* fragment) {
    void* object = nullptr;
    if (fragment == nullptr ||
        fragment->QueryInterface(__uuidof(IRawElementProviderSimple), &object) != S_OK) {
        return nullptr;
    }
    return static_cast<IRawElementProviderSimple*>(object);
}

IRawElementProviderFragment* FragmentOf(IRawElementProviderSimple* simple) {
    void* object = nullptr;
    if (simple == nullptr ||
        simple->QueryInterface(__uuidof(IRawElementProviderFragment), &object) != S_OK) {
        return nullptr;
    }
    return static_cast<IRawElementProviderFragment*>(object);
}

bool ReadInt(IRawElementProviderSimple* provider, PROPERTYID id, LONG expected) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_I4 && value.lVal == expected;
    VariantClear(&value);
    return ok;
}

bool ReadBool(IRawElementProviderSimple* provider, PROPERTYID id, bool expected) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_BOOL &&
        (value.boolVal == VARIANT_TRUE) == expected;
    VariantClear(&value);
    return ok;
}

bool ReadDouble(IRawElementProviderSimple* provider, PROPERTYID id, double expected) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_R8 &&
        std::abs(value.dblVal - expected) < 0.001;
    VariantClear(&value);
    return ok;
}

bool ReadString(IRawElementProviderSimple* provider, PROPERTYID id, const wchar_t* expected) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_BSTR && value.bstrVal != nullptr &&
        std::wstring(value.bstrVal, SysStringLen(value.bstrVal)) == expected;
    VariantClear(&value);
    return ok;
}

bool ReadEmpty(IRawElementProviderSimple* provider, PROPERTYID id) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_EMPTY;
    VariantClear(&value);
    return ok;
}

bool ReadRect(IRawElementProviderSimple* provider, PROPERTYID id, const UiaRect& expected) {
    VARIANT value;
    VariantInit(&value);
    if (provider->GetPropertyValue(id, &value) != S_OK ||
        value.vt != (VT_ARRAY | VT_R8) || value.parray == nullptr) {
        VariantClear(&value);
        return false;
    }
    double coordinates[4] = {0.0, 0.0, 0.0, 0.0};
    bool ok = true;
    for (LONG index = 0; index < 4; ++index) {
        if (FAILED(SafeArrayGetElement(value.parray, &index, &coordinates[index]))) {
            ok = false;
            break;
        }
    }
    VariantClear(&value);
    return ok &&
        std::abs(coordinates[0] - expected.left) < 0.001 &&
        std::abs(coordinates[1] - expected.top) < 0.001 &&
        std::abs(coordinates[2] - expected.width) < 0.001 &&
        std::abs(coordinates[3] - expected.height) < 0.001;
}

bool ReadRuntimeId(IRawElementProviderFragment* fragment, int* element_part) {
    SAFEARRAY* runtime_id = nullptr;
    if (fragment->GetRuntimeId(&runtime_id) != S_OK || runtime_id == nullptr) {
        return false;
    }
    LONG index = 0;
    int prefix = 0;
    int part = 0;
    const bool ok =
        SUCCEEDED(SafeArrayGetElement(runtime_id, &index, &prefix)) && prefix == UiaAppendRuntimeId;
    index = 1;
    const bool read_part = ok && SUCCEEDED(SafeArrayGetElement(runtime_id, &index, &part));
    SafeArrayDestroy(runtime_id);
    if (element_part != nullptr) {
        *element_part = part;
    }
    return read_part;
}

int RuntimeIdPart(Element* element) {
    return static_cast<int>(
        reinterpret_cast<std::uintptr_t>(element) & 0x7fffffffU);
}

bool NameIs(IRawElementProviderFragment* fragment, const wchar_t* expected) {
    IRawElementProviderSimple* simple = SimpleOf(fragment);
    if (simple == nullptr) {
        return false;
    }
    const bool ok = ReadString(simple, UIA_NamePropertyId, expected);
    simple->Release();
    return ok;
}

}  // namespace

int main() {
    TestHost host;
    host.hwnd = CreateHostWindow();
    NOPEUI_CHECK(host.hwnd != nullptr);

    POINT origin{0, 0};
    NOPEUI_CHECK(ClientToScreen(host.hwnd, &origin) != FALSE);

    auto label = nopeui::Label::Create(L"Caption");
    auto button = nopeui::Button::Create(L"Apply");
    auto toggle = nopeui::ToggleButton::Create(L"Pin");
    auto slider = nopeui::Slider::Create(0.5, 0.0, 1.0);
    auto box = nopeui::TextBox::Create(L"hello");

    // Identity: the provider answers both of its interfaces and refuses the
    // patterns the element does not support.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, label.Get(), nullptr);
        NOPEUI_CHECK(fragment != nullptr);
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IRawElementProviderSimple), nullptr) == E_INVALIDARG);

        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IRawElementProviderFragment), &object) == S_OK);
        NOPEUI_CHECK(object == fragment);
        static_cast<IRawElementProviderFragment*>(object)->Release();

        object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IRawElementProviderSimple), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        static_cast<IRawElementProviderSimple*>(object)->Release();

        object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IUnknown), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        static_cast<IUnknown*>(object)->Release();

        object = reinterpret_cast<void*>(fragment);
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IInvokeProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(object == nullptr);
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IUIAutomation), &object) == E_NOINTERFACE);

        // Provider options are server side and refuse a null destination.
        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(simple->get_ProviderOptions(nullptr) == E_INVALIDARG);
        ProviderOptions options = ProviderOptions_ClientSideProvider;
        NOPEUI_CHECK(simple->get_ProviderOptions(&options) == S_OK);
        NOPEUI_CHECK(options == ProviderOptions_ServerSideProvider);

        // A label has no patterns at all.
        IUnknown* pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_InvokePatternId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_InvokePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_TextPatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        NOPEUI_CHECK(simple->GetPatternProvider(12345, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        simple->Release();
        fragment->Release();
    }

    // Each control exposes exactly the pattern interfaces it implements.
    {
        struct PatternCase {
            Element* element;
            const IID* supported;
            const IID* refused;
        };
        const PatternCase cases[] = {
            {button.Get(), &__uuidof(IInvokeProvider), &__uuidof(IToggleProvider)},
            {toggle.Get(), &__uuidof(IToggleProvider), &__uuidof(IRangeValueProvider)},
            {slider.Get(), &__uuidof(IRangeValueProvider), &__uuidof(IValueProvider)},
            {box.Get(), &__uuidof(IValueProvider), &__uuidof(IRangeValueProvider)},
        };

        for (const PatternCase& entry : cases) {
            IRawElementProviderFragment* fragment =
                nopeui::detail_automation::MakeElementProvider(&host, entry.element, nullptr);
            NOPEUI_CHECK(fragment != nullptr);
            void* object = nullptr;
            NOPEUI_CHECK(fragment->QueryInterface(*entry.supported, &object) == S_OK);
            NOPEUI_CHECK(object != nullptr);
            static_cast<IUnknown*>(object)->Release();
            object = reinterpret_cast<void*>(fragment);
            NOPEUI_CHECK(fragment->QueryInterface(*entry.refused, &object) == E_NOINTERFACE);
            NOPEUI_CHECK(object == nullptr);
            fragment->Release();
        }

        // The text box also offers the text pattern.
        IRawElementProviderFragment* box_fragment =
            nopeui::detail_automation::MakeElementProvider(&host, box.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(box_fragment->QueryInterface(__uuidof(ITextProvider), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        static_cast<IUnknown*>(object)->Release();

        // The same set is reported through GetPatternProvider.
        IRawElementProviderSimple* simple = SimpleOf(box_fragment);
        NOPEUI_CHECK(simple != nullptr);
        IUnknown* pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_ValuePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern != nullptr);
        pattern->Release();
        pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_TextPatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern != nullptr);
        pattern->Release();
        pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_RangeValuePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_InvokePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_TogglePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        NOPEUI_CHECK(simple->GetPatternProvider(UIA_ScrollPatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);
        simple->Release();
        box_fragment->Release();
    }

    // SelectionItem: pattern availability, state, container and the three
    // actions map straight onto the element hooks.
    {
        auto selectable = StubElement::Create();
        selectable->role = AccessibleRole::ListItem;
        selectable->name = L"Row";
        selectable->selection_item = true;
        selectable->selection_container = selectable.Get();

        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(
                &host, selectable.Get(), nullptr);
        NOPEUI_CHECK(fragment != nullptr);

        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(
            __uuidof(ISelectionItemProvider), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        auto* selection = static_cast<ISelectionItemProvider*>(object);
        BOOL selected = TRUE;
        NOPEUI_CHECK(selection->get_IsSelected(&selected) == S_OK);
        NOPEUI_CHECK(selected == FALSE);
        NOPEUI_CHECK(selection->Select() == S_OK);
        NOPEUI_CHECK(selectable->select_calls == 1);
        NOPEUI_CHECK(selectable->selection_selected);
        NOPEUI_CHECK(selection->AddToSelection() == S_OK);
        NOPEUI_CHECK(selectable->add_calls == 1);
        NOPEUI_CHECK(selection->RemoveFromSelection() == S_OK);
        NOPEUI_CHECK(selectable->remove_calls == 1);
        NOPEUI_CHECK(!selectable->selection_selected);

        IRawElementProviderSimple* container = nullptr;
        NOPEUI_CHECK(selection->get_SelectionContainer(&container) == S_OK);
        NOPEUI_CHECK(container != nullptr);
        VARIANT name{};
        NOPEUI_CHECK(container->GetPropertyValue(UIA_NamePropertyId, &name) == S_OK);
        NOPEUI_CHECK(name.vt == VT_BSTR);
        NOPEUI_CHECK(std::wstring(name.bstrVal) == L"Row");
        VariantClear(&name);
        container->Release();
        selection->Release();

        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);
        IUnknown* pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(
            UIA_SelectionItemPatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern != nullptr);
        pattern->Release();
        VARIANT value{};
        NOPEUI_CHECK(simple->GetPropertyValue(
            UIA_IsSelectionItemPatternAvailablePropertyId, &value) == S_OK);
        NOPEUI_CHECK(value.vt == VT_BOOL && value.boolVal == VARIANT_TRUE);
        VariantClear(&value);
        NOPEUI_CHECK(simple->GetPropertyValue(
            UIA_SelectionItemIsSelectedPropertyId, &value) == S_OK);
        NOPEUI_CHECK(value.vt == VT_BOOL && value.boolVal == VARIANT_FALSE);
        VariantClear(&value);
        simple->Release();
        fragment->Release();
    }

    // Selection: the container reports its selected items and the two flags.
    {
        auto selected_item = StubElement::Create();
        selected_item->role = AccessibleRole::ListItem;
        selected_item->name = L"Row";
        auto container = StubElement::Create();
        container->selection = true;
        container->selection_items.push_back(selected_item.Get());

        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(
                &host, container.Get(), nullptr);
        NOPEUI_CHECK(fragment != nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(
            __uuidof(ISelectionProvider), &object) == S_OK);
        NOPEUI_CHECK(object != nullptr);
        auto* selection_pattern = static_cast<ISelectionProvider*>(object);

        BOOL multiple = TRUE;
        BOOL required = TRUE;
        NOPEUI_CHECK(selection_pattern->get_CanSelectMultiple(&multiple) == S_OK);
        NOPEUI_CHECK(multiple == FALSE);
        NOPEUI_CHECK(selection_pattern->get_IsSelectionRequired(&required) == S_OK);
        NOPEUI_CHECK(required == FALSE);

        SAFEARRAY* selected = nullptr;
        NOPEUI_CHECK(selection_pattern->GetSelection(&selected) == S_OK);
        NOPEUI_CHECK(selected != nullptr);
        LONG lower = 0;
        LONG upper = -1;
        NOPEUI_CHECK(SafeArrayGetLBound(selected, 1, &lower) == S_OK);
        NOPEUI_CHECK(SafeArrayGetUBound(selected, 1, &upper) == S_OK);
        NOPEUI_CHECK(lower == 0);
        NOPEUI_CHECK(upper == 0);
        IRawElementProviderSimple* item = nullptr;
        NOPEUI_CHECK(SafeArrayGetElement(selected, &lower, &item) == S_OK);
        NOPEUI_CHECK(item != nullptr);
        item->Release();
        SafeArrayDestroy(selected);
        selection_pattern->Release();

        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);
        IUnknown* pattern = nullptr;
        NOPEUI_CHECK(simple->GetPatternProvider(
            UIA_SelectionPatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern != nullptr);
        pattern->Release();
        VARIANT value{};
        NOPEUI_CHECK(simple->GetPropertyValue(
            UIA_IsSelectionPatternAvailablePropertyId, &value) == S_OK);
        NOPEUI_CHECK(value.vt == VT_BOOL && value.boolVal == VARIANT_TRUE);
        VariantClear(&value);
        NOPEUI_CHECK(simple->GetPropertyValue(
            UIA_SelectionCanSelectMultiplePropertyId, &value) == S_OK);
        NOPEUI_CHECK(value.vt == VT_BOOL && value.boolVal == VARIANT_FALSE);
        VariantClear(&value);
        NOPEUI_CHECK(simple->GetPropertyValue(
            UIA_SelectionIsSelectionRequiredPropertyId, &value) == S_OK);
        NOPEUI_CHECK(value.vt == VT_BOOL && value.boolVal == VARIANT_FALSE);
        VariantClear(&value);
        simple->Release();
        fragment->Release();
    }

    // Every role maps to its UI Automation control type.
    {
        struct RoleCase {
            AccessibleRole role;
            LONG control_type;
        };
        const RoleCase cases[] = {
            {AccessibleRole::Text, UIA_TextControlTypeId},
            {AccessibleRole::Button, UIA_ButtonControlTypeId},
            {AccessibleRole::CheckBox, UIA_CheckBoxControlTypeId},
            {AccessibleRole::RadioButton, UIA_RadioButtonControlTypeId},
            {AccessibleRole::Edit, UIA_EditControlTypeId},
            {AccessibleRole::Slider, UIA_SliderControlTypeId},
            {AccessibleRole::ProgressBar, UIA_ProgressBarControlTypeId},
            {AccessibleRole::Group, UIA_GroupControlTypeId},
            {AccessibleRole::Window, UIA_WindowControlTypeId},
            {AccessibleRole::MenuBar, UIA_MenuBarControlTypeId},
            {AccessibleRole::List, UIA_ListControlTypeId},
            {AccessibleRole::ListItem, UIA_ListItemControlTypeId},
            {AccessibleRole::Header, UIA_HeaderControlTypeId},
            {AccessibleRole::HeaderItem, UIA_HeaderItemControlTypeId},
            {AccessibleRole::Menu, UIA_MenuControlTypeId},
            {AccessibleRole::MenuItem, UIA_MenuItemControlTypeId},
            {AccessibleRole::Pane, UIA_PaneControlTypeId},
        };
        for (const RoleCase& entry : cases) {
            auto stub = StubElement::Create();
            stub->role = entry.role;
            IRawElementProviderSimple* simple =
                nopeui::detail_automation::MakeElementProviderSimple(&host, stub.Get(), nullptr);
            NOPEUI_CHECK(simple != nullptr);
            NOPEUI_CHECK(ReadInt(simple, UIA_ControlTypePropertyId, entry.control_type));
            simple->Release();
        }
    }

    // Property values: geometry, identity and the state flags.
    {
        button->Arrange(nopeui::Rect{10.0f, 20.0f, 30.0f, 40.0f});
        const nopeui::Rect bounds = button->Bounds();
        NOPEUI_CHECK(!bounds.IsEmpty());

        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, button.Get(), nullptr);
        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(simple->GetPropertyValue(UIA_NamePropertyId, nullptr) == E_INVALIDARG);

        NOPEUI_CHECK(ReadString(simple, UIA_NamePropertyId, L"Apply"));
        NOPEUI_CHECK(ReadInt(simple, UIA_ControlTypePropertyId, UIA_ButtonControlTypeId));
        NOPEUI_CHECK(ReadString(simple, UIA_ClassNamePropertyId, L"NopeUI.Control"));
        NOPEUI_CHECK(ReadString(simple, UIA_FrameworkIdPropertyId, L"NopeUI"));
        NOPEUI_CHECK(ReadInt(simple, UIA_ProcessIdPropertyId, static_cast<LONG>(GetCurrentProcessId())));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsControlElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsContentElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsEnabledPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsKeyboardFocusablePropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsInvokePatternAvailablePropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsTogglePatternAvailablePropertyId, false));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsValuePatternAvailablePropertyId, false));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsOffscreenPropertyId, false));

        const UiaRect expected{
            static_cast<double>(origin.x) + static_cast<double>(bounds.x),
            static_cast<double>(origin.y) + static_cast<double>(bounds.y),
            static_cast<double>(bounds.width),
            static_cast<double>(bounds.height)};
        NOPEUI_CHECK(ReadRect(simple, UIA_BoundingRectanglePropertyId, expected));

        // Unknown properties come back empty instead of failing.
        NOPEUI_CHECK(ReadEmpty(simple, 12345));

        // The focus flag follows the host.
        host.focused = button.Get();
        NOPEUI_CHECK(ReadBool(simple, UIA_HasKeyboardFocusPropertyId, true));
        host.focused = label.Get();
        NOPEUI_CHECK(ReadBool(simple, UIA_HasKeyboardFocusPropertyId, false));
        host.focused = nullptr;

        // Disabled state is reported through IsEnabled.
        button->SetEnabled(false);
        NOPEUI_CHECK(ReadBool(simple, UIA_IsEnabledPropertyId, false));
        button->SetEnabled(true);

        // The automation id carries the runtime id suffix.
        VARIANT automation_id;
        VariantInit(&automation_id);
        NOPEUI_CHECK(simple->GetPropertyValue(UIA_AutomationIdPropertyId, &automation_id) == S_OK);
        NOPEUI_CHECK(automation_id.vt == VT_BSTR && automation_id.bstrVal != nullptr);
        NOPEUI_CHECK(std::wstring(automation_id.bstrVal, SysStringLen(automation_id.bstrVal)).rfind(L"NopeUI.", 0) == 0);
        VariantClear(&automation_id);

        NOPEUI_CHECK(fragment->get_BoundingRectangle(nullptr) == E_INVALIDARG);
        UiaRect rect{};
        NOPEUI_CHECK(fragment->get_BoundingRectangle(&rect) == S_OK);
        NOPEUI_CHECK(std::abs(rect.left - expected.left) < 0.001);
        NOPEUI_CHECK(std::abs(rect.width - expected.width) < 0.001);

        NOPEUI_CHECK(fragment->GetEmbeddedFragmentRoots(nullptr) == E_INVALIDARG);
        SAFEARRAY* roots = reinterpret_cast<SAFEARRAY*>(1);
        NOPEUI_CHECK(fragment->GetEmbeddedFragmentRoots(&roots) == S_OK);
        NOPEUI_CHECK(roots == nullptr);

        IRawElementProviderSimple* host_provider = reinterpret_cast<IRawElementProviderSimple*>(1);
        NOPEUI_CHECK(simple->get_HostRawElementProvider(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(simple->get_HostRawElementProvider(&host_provider) == S_OK);
        NOPEUI_CHECK(host_provider == nullptr);

        // An element with empty bounds reports itself as offscreen.
        auto unarranged = nopeui::Label::Create(L"Loose");
        IRawElementProviderSimple* loose =
            nopeui::detail_automation::MakeElementProviderSimple(&host, unarranged.Get(), nullptr);
        NOPEUI_CHECK(loose != nullptr);
        NOPEUI_CHECK(ReadBool(loose, UIA_IsOffscreenPropertyId, true));
        loose->Release();

        simple->Release();
        fragment->Release();
    }

    // Runtime ids are stable per element and start with the append marker.
    {
        IRawElementProviderFragment* first =
            nopeui::detail_automation::MakeElementProvider(&host, button.Get(), nullptr);
        IRawElementProviderFragment* second =
            nopeui::detail_automation::MakeElementProvider(&host, button.Get(), nullptr);
        NOPEUI_CHECK(first->GetRuntimeId(nullptr) == E_INVALIDARG);

        int first_part = 0;
        int second_part = 0;
        NOPEUI_CHECK(ReadRuntimeId(first, &first_part));
        NOPEUI_CHECK(ReadRuntimeId(second, &second_part));
        NOPEUI_CHECK(first_part == second_part);
        NOPEUI_CHECK(first_part == RuntimeIdPart(button.Get()));
        first->Release();
        second->Release();
    }

    // Navigation follows the element tree: children, siblings and parents.
    {
        auto panel = nopeui::StackPanel::Create(0.0f);
        auto first = nopeui::Button::Create(L"First");
        auto second = nopeui::Button::Create(L"Second");
        auto third = nopeui::Button::Create(L"Third");
        panel->Add(first);
        panel->Add(second);
        panel->Add(third);

        IRawElementProviderFragment* root =
            nopeui::detail_automation::MakeElementProvider(&host, panel.Get(), nullptr);
        NOPEUI_CHECK(root->Navigate(NavigateDirection_FirstChild, nullptr) == E_INVALIDARG);

        IRawElementProviderFragment* child = nullptr;
        NOPEUI_CHECK(root->Navigate(NavigateDirection_FirstChild, &child) == S_OK);
        NOPEUI_CHECK(child != nullptr);
        NOPEUI_CHECK(NameIs(child, L"First"));

        // Next sibling walks forward, previous sibling walks back.
        IRawElementProviderFragment* sibling = nullptr;
        NOPEUI_CHECK(child->Navigate(NavigateDirection_NextSibling, &sibling) == S_OK);
        NOPEUI_CHECK(sibling != nullptr);
        NOPEUI_CHECK(NameIs(sibling, L"Second"));

        IRawElementProviderFragment* previous = nullptr;
        NOPEUI_CHECK(sibling->Navigate(NavigateDirection_PreviousSibling, &previous) == S_OK);
        NOPEUI_CHECK(previous != nullptr);
        NOPEUI_CHECK(NameIs(previous, L"First"));

        IRawElementProviderFragment* before_first = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(child->Navigate(NavigateDirection_PreviousSibling, &before_first) == S_OK);
        NOPEUI_CHECK(before_first == nullptr);

        // The parent of a child is the panel; the parent of the root is absent.
        IRawElementProviderFragment* parent = nullptr;
        NOPEUI_CHECK(child->Navigate(NavigateDirection_Parent, &parent) == S_OK);
        NOPEUI_CHECK(parent != nullptr);
        int parent_part = 0;
        NOPEUI_CHECK(ReadRuntimeId(parent, &parent_part));
        NOPEUI_CHECK(parent_part == RuntimeIdPart(panel.Get()));

        IRawElementProviderFragment* above_root = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(root->Navigate(NavigateDirection_Parent, &above_root) == S_OK);
        NOPEUI_CHECK(above_root == nullptr);

        // A leaf reports no children, and the last child is the final sibling.
        IRawElementProviderFragment* leaf_child = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(child->Navigate(NavigateDirection_FirstChild, &leaf_child) == S_OK);
        NOPEUI_CHECK(leaf_child == nullptr);

        IRawElementProviderFragment* last = nullptr;
        NOPEUI_CHECK(root->Navigate(NavigateDirection_LastChild, &last) == S_OK);
        NOPEUI_CHECK(last != nullptr);
        NOPEUI_CHECK(NameIs(last, L"Third"));
        IRawElementProviderFragment* after_last = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(last->Navigate(NavigateDirection_NextSibling, &after_last) == S_OK);
        NOPEUI_CHECK(after_last == nullptr);

        // Without a fragment root the tree root reports none.
        IRawElementProviderFragmentRoot* fragment_root = nullptr;
        NOPEUI_CHECK(child->get_FragmentRoot(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(child->get_FragmentRoot(&fragment_root) == S_OK);
        NOPEUI_CHECK(fragment_root == nullptr);

        parent->Release();
        previous->Release();
        sibling->Release();
        last->Release();
        child->Release();
        root->Release();
    }

    // With a fragment root attached, the root of the tree reports it and the
    // provider keeps the root alive until the last release.
    {
        StubRoot* stub_root = StubRoot::Create();
        stub_root->AddRef();
        NOPEUI_CHECK(stub_root->Release() == 1);

        auto leaf = nopeui::Button::Create(L"Leaf");
        IRawElementProviderFragment* provider =
            nopeui::detail_automation::MakeElementProvider(&host, leaf.Get(), stub_root);
        NOPEUI_CHECK(provider != nullptr);

        IRawElementProviderFragmentRoot* fragment_root = nullptr;
        NOPEUI_CHECK(provider->get_FragmentRoot(&fragment_root) == S_OK);
        NOPEUI_CHECK(fragment_root == stub_root);
        fragment_root->Release();

        IRawElementProviderFragment* above = nullptr;
        NOPEUI_CHECK(provider->Navigate(NavigateDirection_Parent, &above) == S_OK);
        NOPEUI_CHECK(above != nullptr);
        void* expected_fragment = nullptr;
        NOPEUI_CHECK(stub_root->QueryInterface(__uuidof(IRawElementProviderFragment), &expected_fragment) == S_OK);
        NOPEUI_CHECK(above == static_cast<IRawElementProviderFragment*>(expected_fragment));
        above->Release();
        static_cast<IRawElementProviderFragment*>(expected_fragment)->Release();

        // The constructor and the destructor balance the root reference, so the
        // last release deletes it.
        provider->Release();
    }

    // SetFocus forwards to the host only for focusable elements.
    {
        IRawElementProviderFragment* button_provider =
            nopeui::detail_automation::MakeElementProvider(&host, button.Get(), nullptr);
        host.focused = nullptr;
        NOPEUI_CHECK(button_provider->SetFocus() == S_OK);
        NOPEUI_CHECK(host.focused == button.Get());

        auto stub = StubElement::Create();
        IRawElementProviderFragment* stub_provider =
            nopeui::detail_automation::MakeElementProvider(&host, stub.Get(), nullptr);
        host.focused = nullptr;
        NOPEUI_CHECK(stub_provider->SetFocus() == S_OK);
        NOPEUI_CHECK(host.focused == nullptr);
        stub_provider->Release();
        button_provider->Release();
    }

    // Invoke honours the pattern, the enabled state and the action.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, button.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IInvokeProvider), &object) == S_OK);
        IInvokeProvider* invoke = static_cast<IInvokeProvider*>(object);

        int clicks = 0;
        button->SetOnClick([&clicks]() { ++clicks; });
        NOPEUI_CHECK(invoke->Invoke() == S_OK);
        NOPEUI_CHECK(clicks == 1);

        button->SetEnabled(false);
        NOPEUI_CHECK(invoke->Invoke() == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(clicks == 1);
        button->SetEnabled(true);

        // A label never offers the pattern, so it cannot be invoked at all.
        void* label_object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IInvokeProvider), &label_object) == S_OK);
        static_cast<IInvokeProvider*>(label_object)->Release();

        invoke->Release();
        fragment->Release();
    }

    // Toggle reports the state and flips it when allowed.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, toggle.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IToggleProvider), &object) == S_OK);
        IToggleProvider* toggle_pattern = static_cast<IToggleProvider*>(object);

        ToggleState state = ToggleState_Indeterminate;
        NOPEUI_CHECK(toggle_pattern->get_ToggleState(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(toggle_pattern->get_ToggleState(&state) == S_OK);
        NOPEUI_CHECK(state == ToggleState_Off);
        NOPEUI_CHECK(toggle_pattern->Toggle() == S_OK);
        NOPEUI_CHECK(toggle->IsChecked());
        NOPEUI_CHECK(toggle_pattern->get_ToggleState(&state) == S_OK);
        NOPEUI_CHECK(state == ToggleState_On);

        toggle->SetEnabled(false);
        NOPEUI_CHECK(toggle_pattern->Toggle() == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(toggle->IsChecked());
        toggle->SetEnabled(true);

        // An element without the pattern reports the state as indeterminate.
        auto plain = StubElement::Create();
        IRawElementProviderSimple* plain_simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, plain.Get(), nullptr);
        void* plain_object = nullptr;
        NOPEUI_CHECK(plain_simple->QueryInterface(__uuidof(IToggleProvider), &plain_object) == E_NOINTERFACE);
        NOPEUI_CHECK(plain_simple->GetPropertyValue(UIA_ToggleToggleStatePropertyId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(ReadEmpty(plain_simple, UIA_ToggleToggleStatePropertyId));
        plain_simple->Release();

        toggle_pattern->Release();
        fragment->Release();
    }

    // Value pattern: read, write and the disabled rejection.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, box.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IValueProvider), &object) == S_OK);
        IValueProvider* value = static_cast<IValueProvider*>(object);

        BSTR text = nullptr;
        NOPEUI_CHECK(value->get_Value(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(value->get_Value(&text) == S_OK);
        NOPEUI_CHECK(std::wstring(text, SysStringLen(text)) == L"hello");
        SysFreeString(text);

        NOPEUI_CHECK(value->SetValue(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(value->SetValue(L"typed") == S_OK);
        NOPEUI_CHECK(box->Text() == L"typed");

        box->SetEnabled(false);
        NOPEUI_CHECK(value->SetValue(L"blocked") == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(box->Text() == L"typed");
        box->SetEnabled(true);

        // An element that claims the pattern but refuses the write fails.
        auto stub = StubElement::Create();
        stub->has_value = true;
        stub->value_accepts = false;
        void* stub_object = nullptr;
        IRawElementProviderSimple* stub_simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, stub.Get(), nullptr);
        NOPEUI_CHECK(stub_simple->QueryInterface(__uuidof(IValueProvider), &stub_object) == S_OK);
        IValueProvider* stub_value = static_cast<IValueProvider*>(stub_object);
        NOPEUI_CHECK(stub_value->SetValue(L"nope") == E_FAIL);
        stub_value->Release();
        stub_simple->Release();

        value->Release();
        fragment->Release();
    }

    // Range pattern: the five metrics, the read only state and the setter.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, slider.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IRangeValueProvider), &object) == S_OK);
        IRangeValueProvider* range = static_cast<IRangeValueProvider*>(object);

        double number = 0.0;
        NOPEUI_CHECK(range->get_Value(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->get_Minimum(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->get_Maximum(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->get_SmallChange(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->get_LargeChange(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(range->get_IsReadOnly(nullptr) == E_INVALIDARG);

        NOPEUI_CHECK(range->get_Value(&number) == S_OK && std::abs(number - 0.5) < 0.001);
        NOPEUI_CHECK(range->get_Minimum(&number) == S_OK && std::abs(number) < 0.001);
        NOPEUI_CHECK(range->get_Maximum(&number) == S_OK && std::abs(number - 1.0) < 0.001);
        BOOL read_only = TRUE;
        NOPEUI_CHECK(range->get_IsReadOnly(&read_only) == S_OK && read_only == FALSE);

        NOPEUI_CHECK(range->SetValue(0.75) == S_OK);
        NOPEUI_CHECK(std::abs(slider->Value() - 0.75) < 0.001);

        slider->SetEnabled(false);
        NOPEUI_CHECK(range->SetValue(0.1) == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(std::abs(slider->Value() - 0.75) < 0.001);
        slider->SetEnabled(true);

        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(ReadDouble(simple, UIA_RangeValueValuePropertyId, 0.75));
        NOPEUI_CHECK(ReadDouble(simple, UIA_RangeValueMinimumPropertyId, 0.0));
        NOPEUI_CHECK(ReadDouble(simple, UIA_RangeValueMaximumPropertyId, 1.0));
        NOPEUI_CHECK(ReadBool(simple, UIA_RangeValueIsReadOnlyPropertyId, false));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsRangeValuePatternAvailablePropertyId, true));
        simple->Release();

        // A read only stub keeps its value and reports the flag.
        auto stub = StubElement::Create();
        stub->range = true;
        stub->range_read_only = true;
        stub->range_value = 3.0;
        stub->range_minimum = 1.0;
        stub->range_maximum = 9.0;
        stub->range_small = 0.5;
        stub->range_large = 2.0;
        void* stub_object = nullptr;
        IRawElementProviderSimple* stub_simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, stub.Get(), nullptr);
        NOPEUI_CHECK(stub_simple->QueryInterface(__uuidof(IRangeValueProvider), &stub_object) == S_OK);
        IRangeValueProvider* stub_range = static_cast<IRangeValueProvider*>(stub_object);
        read_only = FALSE;
        NOPEUI_CHECK(stub_range->get_IsReadOnly(&read_only) == S_OK && read_only == TRUE);
        NOPEUI_CHECK(stub_range->SetValue(2.0) == UIA_E_NOTSUPPORTED);
        NOPEUI_CHECK(stub_range->get_SmallChange(&number) == S_OK && std::abs(number - 0.5) < 0.001);
        NOPEUI_CHECK(stub_range->get_LargeChange(&number) == S_OK && std::abs(number - 2.0) < 0.001);
        NOPEUI_CHECK(ReadDouble(stub_simple, UIA_RangeValueSmallChangePropertyId, 0.5));

        // A writable element whose setter refuses reports a plain failure.
        stub->range_read_only = false;
        stub->range_accepts = false;
        NOPEUI_CHECK(stub_range->SetValue(2.0) == E_FAIL);
        stub_range->Release();
        stub_simple->Release();

        // A non-range element refuses the pattern and its properties.
        IRawElementProviderSimple* label_simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, label.Get(), nullptr);
        NOPEUI_CHECK(label_simple->QueryInterface(__uuidof(IRangeValueProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(object == nullptr);
        NOPEUI_CHECK(ReadEmpty(label_simple, UIA_RangeValueValuePropertyId));
        label_simple->Release();

        range->Release();
        fragment->Release();
    }

    // Scroll pattern: deltas map to percentages, reads come from the element.
    {
        auto stub = StubElement::Create();
        stub->scroll = true;
        IRawElementProviderSimple* simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, stub.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(simple->QueryInterface(__uuidof(IScrollProvider), &object) == S_OK);
        IScrollProvider* scroll = static_cast<IScrollProvider*>(object);

        NOPEUI_CHECK(scroll->Scroll(ScrollAmount_SmallIncrement, ScrollAmount_NoAmount) == S_OK);
        NOPEUI_CHECK(std::abs(stub->scrolled_h - 5.0) < 0.001);
        NOPEUI_CHECK(scroll->Scroll(ScrollAmount_LargeIncrement, ScrollAmount_SmallDecrement) == S_OK);
        NOPEUI_CHECK(std::abs(stub->scrolled_h - 25.0) < 0.001);
        NOPEUI_CHECK(std::abs(stub->scrolled_v + 5.0) < 0.001);
        NOPEUI_CHECK(scroll->Scroll(ScrollAmount_SmallDecrement, ScrollAmount_LargeDecrement) == S_OK);
        NOPEUI_CHECK(std::abs(stub->scrolled_h - 20.0) < 0.001);
        NOPEUI_CHECK(std::abs(stub->scrolled_v + 25.0) < 0.001);
        NOPEUI_CHECK(scroll->Scroll(ScrollAmount_NoAmount, ScrollAmount_NoAmount) == S_OK);
        NOPEUI_CHECK(std::abs(stub->scrolled_h - 20.0) < 0.001);
        NOPEUI_CHECK(std::abs(stub->scrolled_v + 25.0) < 0.001);

        NOPEUI_CHECK(scroll->SetScrollPercent(12.5, 62.5) == S_OK);
        NOPEUI_CHECK(std::abs(stub->requested_percent_h - 12.5) < 0.001);
        NOPEUI_CHECK(std::abs(stub->requested_percent_v - 62.5) < 0.001);

        double number = 0.0;
        NOPEUI_CHECK(scroll->get_HorizontalScrollPercent(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(scroll->get_VerticalScrollPercent(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(scroll->get_HorizontalViewSize(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(scroll->get_VerticalViewSize(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(scroll->get_HorizontallyScrollable(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(scroll->get_VerticallyScrollable(nullptr) == E_INVALIDARG);

        NOPEUI_CHECK(scroll->get_HorizontalScrollPercent(&number) == S_OK && std::abs(number) < 0.001);
        NOPEUI_CHECK(scroll->get_VerticalScrollPercent(&number) == S_OK && std::abs(number - 50.0) < 0.001);
        NOPEUI_CHECK(scroll->get_HorizontalViewSize(&number) == S_OK && std::abs(number - 40.0) < 0.001);
        NOPEUI_CHECK(scroll->get_VerticalViewSize(&number) == S_OK && std::abs(number - 25.0) < 0.001);
        BOOL flag = FALSE;
        NOPEUI_CHECK(scroll->get_HorizontallyScrollable(&flag) == S_OK && flag == TRUE);
        NOPEUI_CHECK(scroll->get_VerticallyScrollable(&flag) == S_OK && flag == FALSE);

        stub->SetEnabled(false);
        NOPEUI_CHECK(scroll->Scroll(ScrollAmount_SmallIncrement, ScrollAmount_NoAmount) == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(scroll->SetScrollPercent(0.0, 0.0) == UIA_E_ELEMENTNOTENABLED);
        stub->SetEnabled(true);

        NOPEUI_CHECK(ReadDouble(simple, UIA_ScrollHorizontalScrollPercentPropertyId, 0.0));
        NOPEUI_CHECK(ReadDouble(simple, UIA_ScrollVerticalScrollPercentPropertyId, 50.0));
        NOPEUI_CHECK(ReadDouble(simple, UIA_ScrollHorizontalViewSizePropertyId, 40.0));
        NOPEUI_CHECK(ReadDouble(simple, UIA_ScrollVerticalViewSizePropertyId, 25.0));
        NOPEUI_CHECK(ReadBool(simple, UIA_ScrollHorizontallyScrollablePropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_ScrollVerticallyScrollablePropertyId, false));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsScrollPatternAvailablePropertyId, true));

        scroll->Release();
        simple->Release();

        // A non-scroll element refuses the pattern and reports nothing.
        IRawElementProviderSimple* label_simple =
            nopeui::detail_automation::MakeElementProviderSimple(&host, label.Get(), nullptr);
        NOPEUI_CHECK(label_simple->QueryInterface(__uuidof(IScrollProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(ReadEmpty(label_simple, UIA_ScrollHorizontalScrollPercentPropertyId));
        label_simple->Release();
    }

    // Text pattern entry points hand out the document and selection ranges.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, box.Get(), nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(ITextProvider), &object) == S_OK);
        ITextProvider* text = static_cast<ITextProvider*>(object);

        SupportedTextSelection selection = SupportedTextSelection_None;
        NOPEUI_CHECK(text->get_SupportedTextSelection(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(text->get_SupportedTextSelection(&selection) == S_OK);
        NOPEUI_CHECK(selection == SupportedTextSelection_Single);

        ITextRangeProvider* range = nullptr;
        NOPEUI_CHECK(text->get_DocumentRange(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(text->get_DocumentRange(&range) == S_OK);
        NOPEUI_CHECK(range != nullptr);
        BSTR document = nullptr;
        NOPEUI_CHECK(range->GetText(-1, &document) == S_OK);
        NOPEUI_CHECK(std::wstring(document, SysStringLen(document)) == L"typed");
        SysFreeString(document);
        range->Release();

        NOPEUI_CHECK(text->RangeFromChild(nullptr, nullptr) == E_INVALIDARG);
        ITextRangeProvider* from_child = reinterpret_cast<ITextRangeProvider*>(1);
        NOPEUI_CHECK(text->RangeFromChild(nullptr, &from_child) == S_OK);
        NOPEUI_CHECK(from_child == nullptr);

        NOPEUI_CHECK(text->RangeFromPoint(UiaPoint{0.0, 0.0}, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(text->RangeFromPoint(UiaPoint{0.0, 0.0}, &range) == S_OK);
        NOPEUI_CHECK(range != nullptr);
        range->Release();

        SAFEARRAY* ranges = nullptr;
        LONG index = 0;
        NOPEUI_CHECK(text->GetVisibleRanges(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(text->GetVisibleRanges(&ranges) == S_OK);
        NOPEUI_CHECK(ranges != nullptr);
        IUnknown* visible = nullptr;
        NOPEUI_CHECK(SUCCEEDED(SafeArrayGetElement(ranges, &index, &visible)) && visible != nullptr);
        visible->Release();
        SafeArrayDestroy(ranges);

        ranges = nullptr;
        NOPEUI_CHECK(text->GetSelection(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(text->GetSelection(&ranges) == S_OK);
        NOPEUI_CHECK(ranges != nullptr);
        SafeArrayDestroy(ranges);

        text->Release();
        fragment->Release();
    }

    // A provider without an element answers neutrally instead of crashing.
    {
        IRawElementProviderFragment* fragment =
            nopeui::detail_automation::MakeElementProvider(&host, nullptr, nullptr);
        NOPEUI_CHECK(fragment != nullptr);
        IRawElementProviderSimple* simple = SimpleOf(fragment);
        NOPEUI_CHECK(simple != nullptr);

        NOPEUI_CHECK(ReadEmpty(simple, UIA_NamePropertyId));
        NOPEUI_CHECK(ReadEmpty(simple, UIA_ValueValuePropertyId));
        NOPEUI_CHECK(fragment->Navigate(NavigateDirection_FirstChild, nullptr) == E_INVALIDARG);
        IRawElementProviderFragment* child = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(fragment->Navigate(NavigateDirection_FirstChild, &child) == S_OK);
        NOPEUI_CHECK(child == nullptr);

        UiaRect rect{1.0, 1.0, 1.0, 1.0};
        NOPEUI_CHECK(fragment->get_BoundingRectangle(&rect) == S_OK);
        NOPEUI_CHECK(rect.left == 0.0 && rect.width == 0.0);

        NOPEUI_CHECK(fragment->SetFocus() == S_OK);
        NOPEUI_CHECK(fragment->GetEmbeddedFragmentRoots(nullptr) == E_INVALIDARG);

        void* object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IToggleProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(object == nullptr);
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IInvokeProvider), &object) == E_NOINTERFACE);
        NOPEUI_CHECK(object == nullptr);

        // Text ranges built from a null element stay empty.
        ITextRangeProvider* range = nopeui::detail_automation::MakeDocumentRange(&host, nullptr);
        NOPEUI_CHECK(range != nullptr);
        BSTR empty = nullptr;
        NOPEUI_CHECK(range->GetText(-1, &empty) == S_OK);
        NOPEUI_CHECK(empty == nullptr || SysStringLen(empty) == 0);
        SysFreeString(empty);
        range->Release();

        simple->Release();
        fragment->Release();
    }

    NOPEUI_CHECK(DestroyWindow(host.hwnd) != FALSE);
    return 0;
}
