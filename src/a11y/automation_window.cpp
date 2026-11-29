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

std::wstring WindowTitle(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0) {
        return L"NopeUI";
    }
    std::wstring title(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(hwnd, title.data(), length + 1);
    title.resize(static_cast<std::size_t>(length));
    return title;
}

class WindowProvider final : public IRawElementProviderSimple,
                             public IRawElementProviderFragment,
                             public IRawElementProviderFragmentRoot {
public:
    explicit WindowProvider(AutomationHost* window) noexcept : window_(window) {
        TrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this), window);
    }

    ~WindowProvider() {
        UntrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this));
    }

    void Detach() noexcept {
        window_ = nullptr;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (iid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (iid == __uuidof(IRawElementProviderFragmentRoot)) {
            *object = static_cast<IRawElementProviderFragmentRoot*>(this);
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

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property, VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        VariantInit(value);
        if (window_ == nullptr) {
            return S_OK;
        }
        switch (property) {
            case UIA_NamePropertyId:
                VariantString(value, WindowTitle(window_->Handle()));
                break;
            case UIA_ControlTypePropertyId:
                VariantInt(value, UIA_WindowControlTypeId);
                break;
            case UIA_IsEnabledPropertyId:
                VariantBool(value, true);
                break;
            case UIA_IsKeyboardFocusablePropertyId:
                VariantBool(value, true);
                break;
            case UIA_HasKeyboardFocusPropertyId:
                VariantBool(value, false);
                break;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
                VariantBool(value, true);
                break;
            case UIA_IsOffscreenPropertyId:
                VariantBool(value, false);
                break;
            case UIA_AutomationIdPropertyId:
                VariantString(value, L"NopeUI.Window");
                break;
            case UIA_ClassNamePropertyId:
                VariantString(value, L"NopeUI.Window");
                break;
            case UIA_FrameworkIdPropertyId:
                VariantString(value, L"NopeUI");
                break;
            case UIA_ProcessIdPropertyId:
                VariantInt(value, static_cast<int>(GetCurrentProcessId()));
                break;
            case UIA_NativeWindowHandlePropertyId:
                VariantInt(
                    value,
                    static_cast<int>(reinterpret_cast<INT_PTR>(window_->Handle())));
                break;
            case UIA_BoundingRectanglePropertyId: {
                UiaRect rect{};
                if (WindowScreenRect(window_, &rect)) {
                    VariantRect(value, rect);
                }
                break;
            }
            default:
                break;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (window_ == nullptr) {
            return S_OK;
        }
        return UiaHostProviderFromHwnd(window_->Handle(), provider);
    }

    HRESULT STDMETHODCALLTYPE Navigate(
        NavigateDirection direction,
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (window_ == nullptr) {
            return S_OK;
        }
        Element* content = window_->ContentElement();
        if (content == nullptr) {
            return S_OK;
        }
        if (direction == NavigateDirection_FirstChild ||
            direction == NavigateDirection_LastChild) {
            *provider = MakeElementProvider(window_, content, this);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = CreateRuntimeId(0);
        return *runtime_id != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr) {
            return E_INVALIDARG;
        }
        UiaRect bounds{};
        WindowScreenRect(window_, &bounds);
        *rect = bounds;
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
        if (window_ == nullptr) {
            return S_OK;
        }
        ::SetFocus(window_->Handle());
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = this;
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(
        double x,
        double y,
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (window_ == nullptr) {
            return S_OK;
        }
        Element* content = window_->ContentElement();
        if (content == nullptr) {
            return S_OK;
        }
        POINT point{static_cast<LONG>(x), static_cast<LONG>(y)};
        ScreenToClient(window_->Handle(), &point);
        Element* hit = content->HitTest(Point{
            static_cast<float>(point.x),
            static_cast<float>(point.y)});
        if (hit != nullptr) {
            *provider = MakeElementProvider(window_, hit, this);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetFocus(
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (window_ == nullptr || window_->FocusedElement() == nullptr) {
            return S_OK;
        }
        *provider = MakeElementProvider(
            window_,
            window_->FocusedElement(),
            this);
        return S_OK;
    }

    LONG references_ = 1;
    AutomationHost* window_ = nullptr;
};


std::unordered_map<AutomationHost*, WindowProvider*>& WindowProviders() {
    static std::unordered_map<AutomationHost*, WindowProvider*> providers;
    return providers;
}

WindowProvider* EnsureWindowProvider(AutomationHost* window) {
    auto& providers = WindowProviders();
    auto found = providers.find(window);
    if (found != providers.end()) {
        return found->second;
    }
    WindowProvider* provider = new WindowProvider(window);
    providers.emplace(window, provider);
    return provider;
}

}  // namespace

bool HandleAutomationGetObject(
    AutomationHost* window,
    HWND hwnd,
    WPARAM wparam,
    LPARAM lparam,
    LRESULT* result) noexcept {
    if (window == nullptr || result == nullptr) {
        return false;
    }
    // UI Automation asks for the root provider with UiaRootObjectId. MSAA's
    // OBJID_CLIENT request is left to DefWindowProc because this window does
    // not expose an IAccessible object.
    if (static_cast<LONG>(lparam) != UiaRootObjectId) {
        return false;
    }
    WindowProvider* provider = EnsureWindowProvider(window);
    *result = UiaReturnRawElementProvider(
        hwnd,
        wparam,
        lparam,
        static_cast<IRawElementProviderSimple*>(provider));
    return true;
}

void ReleaseAutomation(AutomationHost* window) noexcept {
    DisconnectAutomationProviders(window);
    auto& providers = WindowProviders();
    auto found = providers.find(window);
    if (found == providers.end()) {
        return;
    }
    found->second->Detach();
    found->second->Release();
    providers.erase(found);
}

void NotifyAutomationFocus(AutomationHost* window, Element* element) noexcept {
    if (window == nullptr || element == nullptr) {
        return;
    }
    auto& providers = WindowProviders();
    auto found = providers.find(window);
    if (found == providers.end()) {
        return;
    }
    WindowProvider* root = found->second;
    IRawElementProviderSimple* provider =
        MakeElementProviderSimple(window, element, root);
    UiaRaiseAutomationEvent(
        static_cast<IRawElementProviderSimple*>(provider),
        UIA_AutomationFocusChangedEventId);
    provider->Release();
}

}  // namespace nopeui
