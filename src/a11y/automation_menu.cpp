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

class MenuItemProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public IInvokeProvider,
                               public IExpandCollapseProvider {
public:
    MenuItemProvider(
        AutomationHost* window,
        Element* owner,
        std::size_t index,
        std::wstring name,
        IRawElementProviderFragmentRoot* root) noexcept
        : window_(window), owner_(owner), index_(index),
          name_(std::move(name)), root_(root) {
        TrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this), window);
    }

    ~MenuItemProvider() {
        UntrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this));
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IRawElementProviderSimple) || iid == __uuidof(IUnknown)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (iid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (iid == __uuidof(IInvokeProvider)) {
            *object = static_cast<IInvokeProvider*>(this);
        } else if (iid == __uuidof(IExpandCollapseProvider) &&
                   owner_ != nullptr &&
                   owner_->HasAccessibilityMenuItemExpandCollapse()) {
            *object = static_cast<IExpandCollapseProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern == UIA_InvokePatternId) {
            *provider = static_cast<IUnknown*>(static_cast<IInvokeProvider*>(this));
        } else if (pattern == UIA_ExpandCollapsePatternId &&
                   owner_ != nullptr &&
                   owner_->HasAccessibilityMenuItemExpandCollapse()) {
            *provider = static_cast<IUnknown*>(
                static_cast<IExpandCollapseProvider*>(this));
        }
        if (*provider != nullptr) {
            (*provider)->AddRef();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property, VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        VariantInit(value);
        switch (property) {
            case UIA_ControlTypePropertyId:
                VariantInt(value, UIA_MenuItemControlTypeId);
                break;
            case UIA_NamePropertyId:
                VariantString(value, name_);
                break;
            case UIA_IsEnabledPropertyId:
                VariantBool(value, owner_ != nullptr && owner_->IsEnabled());
                break;
            case UIA_IsKeyboardFocusablePropertyId:
                VariantBool(value, owner_ != nullptr && owner_->IsFocusable());
                break;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
                VariantBool(value, true);
                break;
            case UIA_IsInvokePatternAvailablePropertyId:
                VariantBool(value, owner_ != nullptr);
                break;
            case UIA_IsExpandCollapsePatternAvailablePropertyId:
                VariantBool(
                    value,
                    owner_ != nullptr &&
                        owner_->HasAccessibilityMenuItemExpandCollapse());
                break;
            case UIA_ExpandCollapseExpandCollapseStatePropertyId:
                if (owner_ != nullptr &&
                    owner_->HasAccessibilityMenuItemExpandCollapse()) {
                    VariantInt(
                        value,
                        static_cast<int>(
                            owner_->AccessibilityMenuItemExpanded(index_)
                                ? ExpandCollapseState_Expanded
                                : ExpandCollapseState_Collapsed));
                }
                break;
            case UIA_IsOffscreenPropertyId: {
                UiaRect bounds{};
                VariantBool(
                    value,
                    !ElementLocalScreenRect(
                        window_,
                        owner_,
                        owner_ != nullptr
                            ? owner_->AccessibilityMenuItemBounds(index_)
                            : Rect{},
                        &bounds));
                break;
            }
            case UIA_BoundingRectanglePropertyId: {
                UiaRect rect{};
                if (owner_ != nullptr &&
                    ElementLocalScreenRect(
                        window_,
                        owner_,
                        owner_->AccessibilityMenuItemBounds(index_),
                        &rect)) {
                    VariantRect(value, rect);
                }
                break;
            }
            case UIA_ClassNamePropertyId:
                VariantString(value, L"NopeUI.MenuItem");
                break;
            case UIA_FrameworkIdPropertyId:
                VariantString(value, L"NopeUI");
                break;
            case UIA_ProcessIdPropertyId:
                VariantInt(value, static_cast<int>(GetCurrentProcessId()));
                break;
            case UIA_AutomationIdPropertyId:
                if (owner_ != nullptr) {
                    VariantString(
                        value,
                        L"NopeUI.MenuItem." +
                            std::to_wstring(RuntimeIdFor(owner_)) + L"." +
                            std::to_wstring(index_));
                }
                break;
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
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(
        NavigateDirection direction,
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        const std::size_t count = ItemCount();
        if (direction == NavigateDirection_Parent) {
            if (owner_ != nullptr) {
                *provider = MakeElementProvider(window_, owner_, root_);
            }
            return S_OK;
        }
        if (count == 0) {
            return S_OK;
        }
        if (direction == NavigateDirection_NextSibling && index_ + 1 < count) {
            *provider = MakeMenuItemProvider(
                window_, owner_, index_ + 1, ItemName(index_ + 1), root_);
        } else if (direction == NavigateDirection_PreviousSibling && index_ > 0) {
            *provider = MakeMenuItemProvider(
                window_, owner_, index_ - 1, ItemName(index_ - 1), root_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        const int identifier =
            (RuntimeIdFor(owner_) ^ ((static_cast<int>(index_) + 1) * 7919)) & 0x7fffffff;
        *runtime_id = CreateRuntimeId(identifier);
        return *runtime_id != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr) {
            return E_INVALIDARG;
        }
        UiaRect bounds{};
        if (owner_ != nullptr) {
            ElementLocalScreenRect(
                window_,
                owner_,
                owner_->AccessibilityMenuItemBounds(index_),
                &bounds);
        }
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
        if (window_ != nullptr && owner_ != nullptr && owner_->IsFocusable()) {
            window_->FocusFromAccessibility(owner_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = root_;
        if (root_ != nullptr) {
            root_->AddRef();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke() override {
        if (owner_ == nullptr) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!owner_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        return owner_->InvokeAccessibilityMenuItem(index_)
            ? S_OK
            : UIA_E_NOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(
        ExpandCollapseState* state) override {
        if (state == nullptr) {
            return E_INVALIDARG;
        }
        if (owner_ == nullptr ||
            !owner_->HasAccessibilityMenuItemExpandCollapse()) {
            return UIA_E_NOTSUPPORTED;
        }
        *state = owner_->AccessibilityMenuItemExpanded(index_)
            ? ExpandCollapseState_Expanded
            : ExpandCollapseState_Collapsed;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Expand() override {
        if (owner_ == nullptr ||
            !owner_->HasAccessibilityMenuItemExpandCollapse()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!owner_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        return owner_->SetAccessibilityMenuItemExpanded(index_, true)
            ? S_OK
            : UIA_E_NOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (owner_ == nullptr ||
            !owner_->HasAccessibilityMenuItemExpandCollapse()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!owner_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        return owner_->SetAccessibilityMenuItemExpanded(index_, false)
            ? S_OK
            : UIA_E_NOTSUPPORTED;
    }

private:
    std::size_t ItemCount() const {
        std::vector<std::wstring> items;
        if (owner_ != nullptr) {
            owner_->CollectAccessibleMenuItems(items);
        }
        return items.size();
    }

    std::wstring ItemName(std::size_t index) const {
        std::vector<std::wstring> items;
        if (owner_ != nullptr) {
            owner_->CollectAccessibleMenuItems(items);
        }
        return index < items.size() ? items[index] : std::wstring();
    }

    LONG references_ = 1;
    AutomationHost* window_ = nullptr;
    Element* owner_ = nullptr;
    std::size_t index_ = 0;
    std::wstring name_;
    IRawElementProviderFragmentRoot* root_ = nullptr;
};

}  // namespace
}  // namespace nopeui

namespace nopeui {
namespace detail_automation {

IRawElementProviderFragment* MakeMenuItemProvider(
    AutomationHost* window,
    Element* owner,
    std::size_t index,
    std::wstring name,
    IRawElementProviderFragmentRoot* root) {
    return static_cast<IRawElementProviderFragment*>(
        new MenuItemProvider(window, owner, index, std::move(name), root));
}

}  // namespace detail_automation
}  // namespace nopeui
