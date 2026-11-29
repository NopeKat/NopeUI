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
#include "nopeui/controls/button.h"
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

HWND CreateHostWindow(const wchar_t* title) {
    static const wchar_t* const kClassName = L"NopeUI.A11y.WindowHost";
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
        title,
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

// The window provider is created inside the entry point, so the registry the
// provider units already share is the only way to reach it.
IRawElementProviderSimple* TrackedWindowProvider(nopeui::AutomationHost* window) {
    std::lock_guard<std::mutex> lock(nopeui::detail_automation::AutomationProviderMutex());
    for (const auto& entry : nopeui::detail_automation::TrackedAutomationProviders()) {
        if (entry.window != window || entry.provider == nullptr) {
            continue;
        }
        void* root = nullptr;
        if (entry.provider->QueryInterface(__uuidof(IRawElementProviderFragmentRoot), &root) != S_OK) {
            continue;
        }
        static_cast<IRawElementProviderFragmentRoot*>(root)->Release();
        entry.provider->AddRef();
        return entry.provider;
    }
    return nullptr;
}

int TrackedCount(nopeui::AutomationHost* window) {
    std::lock_guard<std::mutex> lock(nopeui::detail_automation::AutomationProviderMutex());
    int count = 0;
    for (const auto& entry : nopeui::detail_automation::TrackedAutomationProviders()) {
        if (entry.window == window) {
            ++count;
        }
    }
    return count;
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

bool ReadEmpty(IRawElementProviderSimple* provider, PROPERTYID id) {
    VARIANT value;
    VariantInit(&value);
    const HRESULT result = provider->GetPropertyValue(id, &value);
    const bool ok = result == S_OK && value.vt == VT_EMPTY;
    VariantClear(&value);
    return ok;
}

IRawElementProviderFragment* FragmentOf(IRawElementProviderSimple* simple) {
    void* object = nullptr;
    if (simple->QueryInterface(__uuidof(IRawElementProviderFragment), &object) != S_OK) {
        return nullptr;
    }
    return static_cast<IRawElementProviderFragment*>(object);
}

IRawElementProviderSimple* SimpleOf(IRawElementProviderFragment* fragment) {
    void* object = nullptr;
    if (fragment == nullptr ||
        fragment->QueryInterface(__uuidof(IRawElementProviderSimple), &object) != S_OK) {
        return nullptr;
    }
    return static_cast<IRawElementProviderSimple*>(object);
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
    host.hwnd = CreateHostWindow(L"window entry host");
    NOPEUI_CHECK(host.hwnd != nullptr);

    POINT origin{0, 0};
    NOPEUI_CHECK(ClientToScreen(host.hwnd, &origin) != FALSE);
    RECT client{};
    NOPEUI_CHECK(GetClientRect(host.hwnd, &client) != FALSE);

    auto button = nopeui::Button::Create(L"Apply");
    button->Arrange(nopeui::Rect{10.0f, 20.0f, 30.0f, 40.0f});
    host.content = button.Get();

    // The entry point only answers the root object request.
    {
        LRESULT result = 0;
        NOPEUI_CHECK(!nopeui::HandleAutomationGetObject(nullptr, host.hwnd, 0, UiaRootObjectId, &result));
        NOPEUI_CHECK(!nopeui::HandleAutomationGetObject(&host, host.hwnd, 0, UiaRootObjectId, nullptr));
        NOPEUI_CHECK(!nopeui::HandleAutomationGetObject(&host, host.hwnd, 0, 0, &result));
        NOPEUI_CHECK(!nopeui::HandleAutomationGetObject(&host, host.hwnd, 0, static_cast<LPARAM>(OBJID_CLIENT), &result));
        NOPEUI_CHECK(TrackedCount(&host) == 0);
    }

    // The first request builds the window provider and tracks it.
    {
        LRESULT result = 0;
        NOPEUI_CHECK(nopeui::HandleAutomationGetObject(&host, host.hwnd, static_cast<WPARAM>(OBJID_CLIENT), UiaRootObjectId, &result));
        NOPEUI_CHECK(TrackedCount(&host) == 1);

        // A second request reuses the cached provider.
        NOPEUI_CHECK(nopeui::HandleAutomationGetObject(&host, host.hwnd, static_cast<WPARAM>(OBJID_CLIENT), UiaRootObjectId, &result));
        NOPEUI_CHECK(TrackedCount(&host) == 1);
    }

    // The window provider describes the host window and its content.
    {
        IRawElementProviderSimple* root = TrackedWindowProvider(&host);
        NOPEUI_CHECK(root != nullptr);

        NOPEUI_CHECK(root->GetPropertyValue(UIA_NamePropertyId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(root->get_ProviderOptions(nullptr) == E_INVALIDARG);
        ProviderOptions options = ProviderOptions_ClientSideProvider;
        NOPEUI_CHECK(root->get_ProviderOptions(&options) == S_OK);
        NOPEUI_CHECK(options == ProviderOptions_ServerSideProvider);

        IUnknown* pattern = reinterpret_cast<IUnknown*>(1);
        NOPEUI_CHECK(root->GetPatternProvider(UIA_InvokePatternId, nullptr) == E_INVALIDARG);
        NOPEUI_CHECK(root->GetPatternProvider(UIA_InvokePatternId, &pattern) == S_OK);
        NOPEUI_CHECK(pattern == nullptr);

        NOPEUI_CHECK(ReadString(root, UIA_NamePropertyId, L"window entry host"));
        NOPEUI_CHECK(ReadInt(root, UIA_ControlTypePropertyId, UIA_WindowControlTypeId));
        NOPEUI_CHECK(ReadString(root, UIA_AutomationIdPropertyId, L"NopeUI.Window"));
        NOPEUI_CHECK(ReadString(root, UIA_ClassNamePropertyId, L"NopeUI.Window"));
        NOPEUI_CHECK(ReadString(root, UIA_FrameworkIdPropertyId, L"NopeUI"));
        NOPEUI_CHECK(ReadInt(root, UIA_ProcessIdPropertyId, static_cast<LONG>(GetCurrentProcessId())));
        NOPEUI_CHECK(ReadInt(root, UIA_NativeWindowHandlePropertyId,
            static_cast<LONG>(reinterpret_cast<INT_PTR>(host.hwnd))));
        NOPEUI_CHECK(ReadBool(root, UIA_IsEnabledPropertyId, true));
        NOPEUI_CHECK(ReadBool(root, UIA_IsKeyboardFocusablePropertyId, true));
        NOPEUI_CHECK(ReadBool(root, UIA_HasKeyboardFocusPropertyId, false));
        NOPEUI_CHECK(ReadBool(root, UIA_IsControlElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(root, UIA_IsContentElementPropertyId, true));
        NOPEUI_CHECK(ReadBool(root, UIA_IsOffscreenPropertyId, false));
        NOPEUI_CHECK(ReadEmpty(root, 12345));

        // The rectangle is the client area in screen coordinates.
        VARIANT rectangle;
        VariantInit(&rectangle);
        NOPEUI_CHECK(root->GetPropertyValue(UIA_BoundingRectanglePropertyId, &rectangle) == S_OK);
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
        NOPEUI_CHECK(std::abs(coordinates[0] - origin.x) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[1] - origin.y) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[2] - client.right) < 0.001);
        NOPEUI_CHECK(std::abs(coordinates[3] - client.bottom) < 0.001);

        // The host provider hands the window over to UI Automation.
        NOPEUI_CHECK(root->get_HostRawElementProvider(nullptr) == E_INVALIDARG);
        IRawElementProviderSimple* host_provider = nullptr;
        NOPEUI_CHECK(root->get_HostRawElementProvider(&host_provider) == S_OK);
        NOPEUI_CHECK(host_provider != nullptr);
        host_provider->Release();

        root->Release();
    }

    // Navigation reaches the content element, and the point and focus lookups
    // come straight from the host.
    {
        IRawElementProviderSimple* window = TrackedWindowProvider(&host);
        NOPEUI_CHECK(window != nullptr);
        IRawElementProviderFragment* root = FragmentOf(window);
        window->Release();
        NOPEUI_CHECK(root != nullptr);

        NOPEUI_CHECK(root->Navigate(NavigateDirection_FirstChild, nullptr) == E_INVALIDARG);
        IRawElementProviderFragment* child = nullptr;
        NOPEUI_CHECK(root->Navigate(NavigateDirection_FirstChild, &child) == S_OK);
        NOPEUI_CHECK(child != nullptr);
        NOPEUI_CHECK(NameIs(child, L"Apply"));
        child->Release();

        IRawElementProviderFragment* last = nullptr;
        NOPEUI_CHECK(root->Navigate(NavigateDirection_LastChild, &last) == S_OK);
        NOPEUI_CHECK(last != nullptr);
        NOPEUI_CHECK(NameIs(last, L"Apply"));
        last->Release();

        // Sibling directions have no meaning at the root.
        IRawElementProviderFragment* sibling = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(root->Navigate(NavigateDirection_NextSibling, &sibling) == S_OK);
        NOPEUI_CHECK(sibling == nullptr);

        NOPEUI_CHECK(root->GetRuntimeId(nullptr) == E_INVALIDARG);
        SAFEARRAY* runtime_id = nullptr;
        NOPEUI_CHECK(root->GetRuntimeId(&runtime_id) == S_OK);
        NOPEUI_CHECK(runtime_id != nullptr);
        LONG index = 0;
        int prefix = 0;
        NOPEUI_CHECK(SUCCEEDED(SafeArrayGetElement(runtime_id, &index, &prefix)));
        NOPEUI_CHECK(prefix == UiaAppendRuntimeId);
        index = 1;
        int part = -1;
        NOPEUI_CHECK(SUCCEEDED(SafeArrayGetElement(runtime_id, &index, &part)));
        NOPEUI_CHECK(part == 0);
        SafeArrayDestroy(runtime_id);

        NOPEUI_CHECK(root->get_BoundingRectangle(nullptr) == E_INVALIDARG);
        UiaRect rect{};
        NOPEUI_CHECK(root->get_BoundingRectangle(&rect) == S_OK);
        NOPEUI_CHECK(std::abs(rect.width - client.right) < 0.001);

        NOPEUI_CHECK(root->GetEmbeddedFragmentRoots(nullptr) == E_INVALIDARG);
        SAFEARRAY* roots = reinterpret_cast<SAFEARRAY*>(1);
        NOPEUI_CHECK(root->GetEmbeddedFragmentRoots(&roots) == S_OK);
        NOPEUI_CHECK(roots == nullptr);

        NOPEUI_CHECK(root->SetFocus() == S_OK);
        NOPEUI_CHECK(root->get_FragmentRoot(nullptr) == E_INVALIDARG);
        IRawElementProviderFragmentRoot* fragment_root = nullptr;
        NOPEUI_CHECK(root->get_FragmentRoot(&fragment_root) == S_OK);
        NOPEUI_CHECK(fragment_root != nullptr);
        fragment_root->Release();

        // A point inside the button resolves to the button, one outside does not.
        IRawElementProviderFragmentRoot* as_root = nullptr;
        void* root_object = nullptr;
        NOPEUI_CHECK(root->QueryInterface(__uuidof(IRawElementProviderFragmentRoot), &root_object) == S_OK);
        as_root = static_cast<IRawElementProviderFragmentRoot*>(root_object);

        NOPEUI_CHECK(as_root->ElementProviderFromPoint(0.0, 0.0, nullptr) == E_INVALIDARG);
        const double inside_x = static_cast<double>(origin.x) + 15.0;
        const double inside_y = static_cast<double>(origin.y) + 25.0;
        IRawElementProviderFragment* hit = nullptr;
        NOPEUI_CHECK(as_root->ElementProviderFromPoint(inside_x, inside_y, &hit) == S_OK);
        NOPEUI_CHECK(hit != nullptr);
        NOPEUI_CHECK(NameIs(hit, L"Apply"));
        hit->Release();

        IRawElementProviderFragment* missed = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(as_root->ElementProviderFromPoint(300.0, 300.0, &missed) == S_OK);
        NOPEUI_CHECK(missed == nullptr);

        // The focus lookup follows the host focus owner.
        NOPEUI_CHECK(as_root->GetFocus(nullptr) == E_INVALIDARG);
        IRawElementProviderFragment* focus = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(as_root->GetFocus(&focus) == S_OK);
        NOPEUI_CHECK(focus == nullptr);

        host.focused = button.Get();
        NOPEUI_CHECK(as_root->GetFocus(&focus) == S_OK);
        NOPEUI_CHECK(focus != nullptr);
        NOPEUI_CHECK(NameIs(focus, L"Apply"));
        focus->Release();
        host.focused = nullptr;

        as_root->Release();
        root->Release();
    }

    // Focus notifications work with and without a cached provider.
    {
        nopeui::NotifyAutomationFocus(&host, nullptr);
        nopeui::NotifyAutomationFocus(nullptr, button.Get());
        NOPEUI_CHECK(TrackedCount(&host) >= 1);

        // The event hands a temporary provider to UI Automation, which may keep
        // its own reference for a moment, so only the surviving entry is checked.
        nopeui::NotifyAutomationFocus(&host, button.Get());
        NOPEUI_CHECK(TrackedCount(&host) >= 1);
    }

    // Releasing the automation drops the providers and detaches the window.
    {
        IRawElementProviderSimple* detached = TrackedWindowProvider(&host);
        NOPEUI_CHECK(detached != nullptr);
        NOPEUI_CHECK(TrackedCount(&host) >= 1);

        nopeui::ReleaseAutomation(&host);
        NOPEUI_CHECK(TrackedCount(&host) == 0);

        // The held provider survived the release but lost its window.
        NOPEUI_CHECK(ReadEmpty(detached, UIA_NamePropertyId));
        NOPEUI_CHECK(ReadEmpty(detached, UIA_ControlTypePropertyId));
        IRawElementProviderFragment* orphan = FragmentOf(detached);
        NOPEUI_CHECK(orphan != nullptr);
        IRawElementProviderFragment* orphan_child = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(orphan->Navigate(NavigateDirection_FirstChild, &orphan_child) == S_OK);
        NOPEUI_CHECK(orphan_child == nullptr);
        NOPEUI_CHECK(orphan->SetFocus() == S_OK);
        orphan->Release();
        detached->Release();

        // Releasing again is a no-op.
        nopeui::ReleaseAutomation(&host);
        NOPEUI_CHECK(TrackedCount(&host) == 0);
        nopeui::ReleaseAutomation(nullptr);

        // Notifications without a provider do nothing.
        nopeui::NotifyAutomationFocus(&host, button.Get());
        NOPEUI_CHECK(TrackedCount(&host) == 0);
    }

    // A new request after the release rebuilds the provider.
    {
        LRESULT result = 0;
        NOPEUI_CHECK(nopeui::HandleAutomationGetObject(&host, host.hwnd, static_cast<WPARAM>(OBJID_CLIENT), UiaRootObjectId, &result));
        NOPEUI_CHECK(TrackedCount(&host) == 1);
        IRawElementProviderSimple* root = TrackedWindowProvider(&host);
        NOPEUI_CHECK(root != nullptr);
        NOPEUI_CHECK(ReadString(root, UIA_NamePropertyId, L"window entry host"));
        root->Release();
        nopeui::ReleaseAutomation(&host);
        NOPEUI_CHECK(TrackedCount(&host) == 0);
    }

    // A host without content answers with no children.
    {
        TestHost empty;
        empty.hwnd = CreateHostWindow(L"");
        NOPEUI_CHECK(empty.hwnd != nullptr);

        LRESULT result = 0;
        NOPEUI_CHECK(nopeui::HandleAutomationGetObject(&empty, empty.hwnd, static_cast<WPARAM>(OBJID_CLIENT), UiaRootObjectId, &result));
        IRawElementProviderSimple* root = TrackedWindowProvider(&empty);
        NOPEUI_CHECK(root != nullptr);
        IRawElementProviderFragment* fragment = FragmentOf(root);
        NOPEUI_CHECK(fragment != nullptr);

        IRawElementProviderFragment* child = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(fragment->Navigate(NavigateDirection_FirstChild, &child) == S_OK);
        NOPEUI_CHECK(child == nullptr);

        IRawElementProviderFragmentRoot* as_root = nullptr;
        void* root_object = nullptr;
        NOPEUI_CHECK(fragment->QueryInterface(__uuidof(IRawElementProviderFragmentRoot), &root_object) == S_OK);
        as_root = static_cast<IRawElementProviderFragmentRoot*>(root_object);
        IRawElementProviderFragment* hit = reinterpret_cast<IRawElementProviderFragment*>(1);
        NOPEUI_CHECK(as_root->ElementProviderFromPoint(0.0, 0.0, &hit) == S_OK);
        NOPEUI_CHECK(hit == nullptr);
        as_root->Release();

        // An untitled window falls back to the framework name.
        NOPEUI_CHECK(ReadString(root, UIA_NamePropertyId, L"NopeUI"));
        fragment->Release();
        root->Release();

        nopeui::ReleaseAutomation(&empty);
        NOPEUI_CHECK(TrackedCount(&empty) == 0);
        NOPEUI_CHECK(DestroyWindow(empty.hwnd) != FALSE);
    }

    NOPEUI_CHECK(DestroyWindow(host.hwnd) != FALSE);
    return 0;
}
