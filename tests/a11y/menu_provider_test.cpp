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
#include <mutex>
#include <string>
#include <vector>

#include "a11y/automation_internal.h"

#include "nopeui/a11y/automation.h"
#include "nopeui/base/geometry.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/layout/element.h"

namespace {

using nopeui::Element;
using nopeui::MenuCommand;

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
    static const wchar_t* const kClassName = L"NopeUI.A11y.MenuHost";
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
        L"menu host",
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

bool HasStringPrefix(IRawElementProviderSimple* provider, PROPERTYID id, const wchar_t* prefix) {
    VARIANT value;
    VariantInit(&value);
    if (provider->GetPropertyValue(id, &value) != S_OK ||
        value.vt != VT_BSTR || value.bstrVal == nullptr) {
        VariantClear(&value);
        return false;
    }
    const bool ok =
        std::wstring(value.bstrVal, SysStringLen(value.bstrVal)).rfind(prefix, 0) == 0;
    VariantClear(&value);
    return ok;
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

int ProviderCount() {
    std::lock_guard<std::mutex> lock(nopeui::detail_automation::AutomationProviderMutex());
    return static_cast<int>(nopeui::detail_automation::TrackedAutomationProviders().size());
}

}  // namespace

int main() {
    TestHost host;
    host.hwnd = CreateHostWindow();
    NOPEUI_CHECK(host.hwnd != nullptr);

    POINT origin{0, 0};
    NOPEUI_CHECK(ClientToScreen(host.hwnd, &origin) != FALSE);

    auto bar = nopeui::MenuBar::Create();
    bar->AddMenu(L"File", {MenuCommand{L"Open", {}}, MenuCommand{L"Recent", {}}});
    bar->AddMenu(L"Edit", {MenuCommand{L"Copy", {}}});
    NOPEUI_CHECK(bar->MenuCount() == 2);
    bar->Arrange(nopeui::Rect{0.0f, 0.0f, 300.0f, 30.0f});

    // The element provider turns painted rows into menu item providers.
    {
        IRawElementProviderFragment* bar_provider =
            nopeui::detail_automation::MakeElementProvider(&host, bar.Get(), nullptr);
        NOPEUI_CHECK(bar_provider != nullptr);

        IRawElementProviderFragment* first = nullptr;
        NOPEUI_CHECK(bar_provider->Navigate(NavigateDirection_FirstChild, &first) == S_OK);
        NOPEUI_CHECK(first != nullptr);
        NOPEUI_CHECK(NameIs(first, L"File"));

        IRawElementProviderFragment* last = nullptr;
        NOPEUI_CHECK(bar_provider->Navigate(NavigateDirection_LastChild, &last) == S_OK);
        NOPEUI_CHECK(last != nullptr);
        NOPEUI_CHECK(NameIs(last, L"Edit"));

        IRawElementProviderSimple* simple = SimpleOf(first);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(ReadInt(simple, UIA_ControlTypePropertyId, UIA_MenuItemControlTypeId));
        simple->Release();

        last->Release();
        first->Release();
        bar_provider->Release();
    }

    // Item identity, state and geometry come from the owning menu bar.
    {
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 1, L"Edit", nullptr);
        NOPEUI_CHECK(item != nullptr);
        IRawElementProviderSimple* simple = SimpleOf(item);
        NOPEUI_CHECK(simple != nullptr);

        NOPEUI_CHECK(simple->GetPropertyValue(UIA_NamePropertyId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(simple->get_ProviderOptions(nullptr) == E_INVALIDARG);
        ProviderOptions options = ProviderOptions_ClientSideProvider;
        NOPEUI_CHECK(simple->get_ProviderOptions(&options) == S_OK);
        NOPEUI_CHECK(options == ProviderOptions_ServerSideProvider);

        NOPEUI_CHECK(ReadString(simple, UIA_NamePropertyId, L"Edit"));
        NOPEUI_CHECK(ReadInt(simple, UIA_ControlTypePropertyId, UIA_MenuItemControlTypeId));
        NOPEUI_CHECK(ReadString(simple, UIA_ClassNamePropertyId, L"NopeUI.MenuItem"));
        NOPEUI_CHECK(ReadString(simple, UIA_FrameworkIdPropertyId, L"NopeUI"));
        NOPEUI_CHECK(ReadInt(simple, UIA_ProcessIdPropertyId, static_cast<LONG>(GetCurrentProcessId())));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsControlElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsContentElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsEnabledPropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsKeyboardFocusablePropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsInvokePatternAvailablePropertyId, true));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsExpandCollapsePatternAvailablePropertyId, true));
        NOPEUI_CHECK(ReadInt(simple, UIA_ExpandCollapseExpandCollapseStatePropertyId,
            ExpandCollapseState_Collapsed));
        NOPEUI_CHECK(HasStringPrefix(simple, UIA_AutomationIdPropertyId, L"NopeUI.MenuItem."));
        NOPEUI_CHECK(ReadEmpty(simple, 12345));

        // Rows inside the arranged strip are on screen and carry a rectangle.
        const nopeui::Rect row = bar->AccessibilityMenuItemBounds(1);
        NOPEUI_CHECK(!row.IsEmpty());
        NOPEUI_CHECK(ReadBool(simple, UIA_IsOffscreenPropertyId, false));

        VARIANT rectangle;
        VariantInit(&rectangle);
        NOPEUI_CHECK(simple->GetPropertyValue(UIA_BoundingRectanglePropertyId, &rectangle) == S_OK);
        NOPEUI_CHECK(rectangle.vt == (VT_ARRAY | VT_R8) && rectangle.parray != nullptr);
        double coordinates[4] = {0.0, 0.0, 0.0, 0.0};
        bool read = true;
        for (LONG slot = 0; slot < 4; ++slot) {
            LONG index = slot;
            if (FAILED(SafeArrayGetElement(rectangle.parray, &index, &coordinates[slot]))) {
                read = false;
            }
        }
        VariantClear(&rectangle);
        NOPEUI_CHECK(read);
        NOPEUI_CHECK(std::abs(coordinates[0] - (static_cast<double>(origin.x) + row.x)) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[2] - row.width) < 0.001);

        NOPEUI_CHECK(item->get_BoundingRectangle(nullptr) == E_INVALIDARG);
        UiaRect raw{};
        NOPEUI_CHECK(item->get_BoundingRectangle(&raw) == S_OK);
        NOPEUI_CHECK(std::abs(raw.width - row.width) < 0.001);

        NOPEUI_CHECK(simple->get_HostRawElementProvider(nullptr) == E_INVALIDARG);
        IRawElementProviderSimple* host_provider = reinterpret_cast<IRawElementProviderSimple*>(1);
        NOPEUI_CHECK(simple->get_HostRawElementProvider(&host_provider) == S_OK);
        NOPEUI_CHECK(host_provider == nullptr);

        NOPEUI_CHECK(item->GetEmbeddedFragmentRoots(nullptr) == E_INVALIDARG);
        SAFEARRAY* roots = reinterpret_cast<SAFEARRAY*>(1);
        NOPEUI_CHECK(item->GetEmbeddedFragmentRoots(&roots) == S_OK);
        NOPEUI_CHECK(roots == nullptr);

        // Without a root the fragment root is absent.
        NOPEUI_CHECK(item->get_FragmentRoot(nullptr) == E_INVALIDARG);
        IRawElementProviderFragmentRoot* fragment_root =
            reinterpret_cast<IRawElementProviderFragmentRoot*>(1);
        NOPEUI_CHECK(item->get_FragmentRoot(&fragment_root) == S_OK);
        NOPEUI_CHECK(fragment_root == nullptr);

        // Disabled rows report the state through the owner.
        bar->SetEnabled(false);
        NOPEUI_CHECK(ReadBool(simple, UIA_IsEnabledPropertyId, false));
        NOPEUI_CHECK(ReadBool(simple, UIA_IsKeyboardFocusablePropertyId, false));
        bar->SetEnabled(true);

        simple->Release();
        item->Release();
    }

    // A row clipped out of the strip reports itself as offscreen.
    {
        auto narrow = nopeui::MenuBar::Create();
        narrow->AddMenu(L"VeryLongTitleForTheStrip", {MenuCommand{L"Go", {}}});
        narrow->AddMenu(L"Second", {MenuCommand{L"Go", {}}});
        narrow->Arrange(nopeui::Rect{0.0f, 0.0f, 20.0f, 30.0f});
        NOPEUI_CHECK(narrow->AccessibilityMenuItemBounds(1).IsEmpty());

        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, narrow.Get(), 1, L"Second", nullptr);
        IRawElementProviderSimple* simple = SimpleOf(item);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(ReadBool(simple, UIA_IsOffscreenPropertyId, true));
        NOPEUI_CHECK(ReadEmpty(simple, UIA_BoundingRectanglePropertyId));
        simple->Release();
        item->Release();
    }

    // Runtime ids mix the owner identity with the row index.
    {
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 1, L"Edit", nullptr);
        NOPEUI_CHECK(item->GetRuntimeId(nullptr) == E_INVALIDARG);
        int part = 0;
        NOPEUI_CHECK(ReadRuntimeId(item, &part));
        const int expected = (RuntimeIdPart(bar.Get()) ^ ((1 + 1) * 7919)) & 0x7fffffff;
        NOPEUI_CHECK(part == expected);
        item->Release();
    }

    // Rows walk to their neighbours and back to the owner, but have no children.
    {
        IRawElementProviderFragment* first = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        IRawElementProviderFragment* second = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 1, L"Edit", nullptr);

        NOPEUI_CHECK(first->Navigate(NavigateDirection_NextSibling, nullptr) == E_INVALIDARG);
        IRawElementProviderFragment* sibling = nullptr;
        NOPEUI_CHECK(first->Navigate(NavigateDirection_NextSibling, &sibling) == S_OK);
        NOPEUI_CHECK(sibling != nullptr);
        NOPEUI_CHECK(NameIs(sibling, L"Edit"));

        IRawElementProviderFragment* previous = nullptr;
        NOPEUI_CHECK(second->Navigate(NavigateDirection_PreviousSibling, &previous) == S_OK);
        NOPEUI_CHECK(previous != nullptr);
        NOPEUI_CHECK(NameIs(previous, L"File"));

        IRawElementProviderFragment* past_end = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(second->Navigate(NavigateDirection_NextSibling, &past_end) == S_OK);
        NOPEUI_CHECK(past_end == nullptr);

        IRawElementProviderFragment* before_start = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(first->Navigate(NavigateDirection_PreviousSibling, &before_start) == S_OK);
        NOPEUI_CHECK(before_start == nullptr);

        IRawElementProviderFragment* parent = nullptr;
        NOPEUI_CHECK(first->Navigate(NavigateDirection_Parent, &parent) == S_OK);
        NOPEUI_CHECK(parent != nullptr);
        NOPEUI_CHECK(NameIs(parent, L"Menu bar"));

        IRawElementProviderFragment* child = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(first->Navigate(NavigateDirection_FirstChild, &child) == S_OK);
        NOPEUI_CHECK(child == nullptr);

        parent->Release();
        previous->Release();
        sibling->Release();
        second->Release();
        first->Release();
    }

    // Invoke opens the row, and the enabled state and the index guard apply.
    {
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(item->QueryInterface(__uuidof(IRawElementProviderSimple), nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(item->QueryInterface(__uuidof(IInvokeProvider), &object) == S_OK);
        IInvokeProvider* invoke = static_cast<IInvokeProvider*>(object);

        NOPEUI_CHECK(invoke->Invoke() == S_OK);
        NOPEUI_CHECK(bar->ActiveMenuIndex() == 0);

        bar->SetEnabled(false);
        NOPEUI_CHECK(invoke->Invoke() == UIA_E_ELEMENTNOTENABLED);
        bar->SetEnabled(true);

        // A row index the menu no longer has reports no support.
        IRawElementProviderFragment* stale = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 9, L"Gone", nullptr);
        void* stale_object = nullptr;
        NOPEUI_CHECK(stale->QueryInterface(__uuidof(IInvokeProvider), &stale_object) == S_OK);
        NOPEUI_CHECK(static_cast<IInvokeProvider*>(stale_object)->Invoke() == UIA_E_NOTSUPPORTED);
        static_cast<IInvokeProvider*>(stale_object)->Release();
        stale->Release();

        // A row without an owner reports no support at all.
        IRawElementProviderFragment* orphan = nopeui::detail_automation::MakeMenuItemProvider(
            &host, nullptr, 0, L"", nullptr);
        void* orphan_object = nullptr;
        NOPEUI_CHECK(orphan->QueryInterface(__uuidof(IInvokeProvider), &orphan_object) == S_OK);
        NOPEUI_CHECK(static_cast<IInvokeProvider*>(orphan_object)->Invoke() == UIA_E_NOTSUPPORTED);
        static_cast<IInvokeProvider*>(orphan_object)->Release();
        orphan->Release();

        invoke->Release();
        item->Release();
    }

    // Expand and collapse mirror the open row of the bar.
    {
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        void* object = nullptr;
        NOPEUI_CHECK(item->QueryInterface(__uuidof(IExpandCollapseProvider), &object) == S_OK);
        IExpandCollapseProvider* expand = static_cast<IExpandCollapseProvider*>(object);

        ExpandCollapseState state = ExpandCollapseState_PartiallyExpanded;
        NOPEUI_CHECK(expand->get_ExpandCollapseState(nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(expand->get_ExpandCollapseState(&state) == S_OK);
        NOPEUI_CHECK(state == ExpandCollapseState_Expanded);
        IRawElementProviderSimple* simple = SimpleOf(item);
        NOPEUI_CHECK(simple != nullptr);
        NOPEUI_CHECK(ReadInt(simple, UIA_ExpandCollapseExpandCollapseStatePropertyId,
            ExpandCollapseState_Expanded));
        simple->Release();

        NOPEUI_CHECK(expand->Collapse() == S_OK);
        NOPEUI_CHECK(bar->ActiveMenuIndex() == -1);
        NOPEUI_CHECK(expand->get_ExpandCollapseState(&state) == S_OK);
        NOPEUI_CHECK(state == ExpandCollapseState_Collapsed);

        NOPEUI_CHECK(expand->Expand() == S_OK);
        NOPEUI_CHECK(bar->ActiveMenuIndex() == 0);

        bar->SetEnabled(false);
        NOPEUI_CHECK(expand->Expand() == UIA_E_ELEMENTNOTENABLED);
        NOPEUI_CHECK(expand->Collapse() == UIA_E_ELEMENTNOTENABLED);
        bar->SetEnabled(true);
        NOPEUI_CHECK(expand->Collapse() == S_OK);

        expand->Release();
        item->Release();

        // A stale index cannot expand or collapse anything.
        IRawElementProviderFragment* stale = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 9, L"Gone", nullptr);
        void* stale_object = nullptr;
        NOPEUI_CHECK(stale->QueryInterface(__uuidof(IExpandCollapseProvider), &stale_object) == S_OK);
        IExpandCollapseProvider* stale_expand = static_cast<IExpandCollapseProvider*>(stale_object);
        NOPEUI_CHECK(stale_expand->Expand() == UIA_E_NOTSUPPORTED);
        NOPEUI_CHECK(stale_expand->Collapse() == UIA_E_NOTSUPPORTED);
        stale_expand->Release();
        stale->Release();

        // An owner without rows refuses the pattern entirely.
        auto caption = nopeui::Label::Create(L"Caption");
        IRawElementProviderFragment* plain = nopeui::detail_automation::MakeMenuItemProvider(
            &host, caption.Get(), 0, L"Caption", nullptr);
        void* plain_object = nullptr;
        NOPEUI_CHECK(plain->QueryInterface(__uuidof(IExpandCollapseProvider), &plain_object) == E_NOINTERFACE);
        NOPEUI_CHECK(plain_object == nullptr);
        IRawElementProviderSimple* plain_simple = SimpleOf(plain);
        NOPEUI_CHECK(plain_simple != nullptr);
        NOPEUI_CHECK(ReadBool(plain_simple, UIA_IsExpandCollapsePatternAvailablePropertyId, false));
        NOPEUI_CHECK(ReadEmpty(plain_simple, UIA_ExpandCollapseExpandCollapseStatePropertyId));
        NOPEUI_CHECK(ReadBool(plain_simple, UIA_IsOffscreenPropertyId, true));
        plain_simple->Release();
        plain->Release();

        // A row without an owner has no expand collapse state either.
        IRawElementProviderFragment* orphan = nopeui::detail_automation::MakeMenuItemProvider(
            &host, nullptr, 0, L"", nullptr);
        void* orphan_object = nullptr;
        NOPEUI_CHECK(orphan->QueryInterface(__uuidof(IExpandCollapseProvider), &orphan_object) == E_NOINTERFACE);
        NOPEUI_CHECK(orphan_object == nullptr);
        NOPEUI_CHECK(orphan->SetFocus() == S_OK);
        orphan->Release();
    }

    // SetFocus moves the host focus only when the row can be focused.
    {
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        host.focused = nullptr;
        NOPEUI_CHECK(item->SetFocus() == S_OK);
        NOPEUI_CHECK(host.focused == bar.Get());

        auto caption = nopeui::Label::Create(L"Caption");
        IRawElementProviderFragment* plain = nopeui::detail_automation::MakeMenuItemProvider(
            &host, caption.Get(), 0, L"Caption", nullptr);
        host.focused = nullptr;
        NOPEUI_CHECK(plain->SetFocus() == S_OK);
        NOPEUI_CHECK(host.focused == nullptr);
        plain->Release();
        item->Release();
    }

    // The provider registry tracks what the window owns.
    {
        const int baseline = ProviderCount();
        IRawElementProviderFragment* item = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        NOPEUI_CHECK(ProviderCount() == baseline + 1);

        // A second provider for the same row is tracked separately.
        IRawElementProviderFragment* copy = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        NOPEUI_CHECK(ProviderCount() == baseline + 2);

        copy->Release();
        NOPEUI_CHECK(ProviderCount() == baseline + 1);
        item->Release();
        NOPEUI_CHECK(ProviderCount() == baseline);

        // Null arguments are ignored instead of tracked.
        nopeui::detail_automation::TrackAutomationProvider(nullptr, &host);
        nopeui::detail_automation::UntrackAutomationProvider(nullptr);
        NOPEUI_CHECK(ProviderCount() == baseline);

        // Disconnecting drops every provider the window still owns.
        IRawElementProviderFragment* kept = nopeui::detail_automation::MakeMenuItemProvider(
            &host, bar.Get(), 0, L"File", nullptr);
        NOPEUI_CHECK(ProviderCount() == baseline + 1);
        nopeui::detail_automation::DisconnectAutomationProviders(&host);
        NOPEUI_CHECK(ProviderCount() == baseline);
        kept->Release();
        NOPEUI_CHECK(ProviderCount() == baseline);
    }

    NOPEUI_CHECK(DestroyWindow(host.hwnd) != FALSE);
    return 0;
}
