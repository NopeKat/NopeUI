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

PROPERTYID ControlTypeForRole(AccessibleRole role) noexcept {
    switch (role) {
        case AccessibleRole::Text:
            return UIA_TextControlTypeId;
        case AccessibleRole::Button:
            return UIA_ButtonControlTypeId;
        case AccessibleRole::CheckBox:
            return UIA_CheckBoxControlTypeId;
        case AccessibleRole::RadioButton:
            return UIA_RadioButtonControlTypeId;
        case AccessibleRole::Edit:
            return UIA_EditControlTypeId;
        case AccessibleRole::Slider:
            return UIA_SliderControlTypeId;
        case AccessibleRole::ProgressBar:
            return UIA_ProgressBarControlTypeId;
        case AccessibleRole::Group:
            return UIA_GroupControlTypeId;
        case AccessibleRole::Window:
            return UIA_WindowControlTypeId;
        case AccessibleRole::MenuBar:
            return UIA_MenuBarControlTypeId;
        case AccessibleRole::Menu:
            return UIA_MenuControlTypeId;
        case AccessibleRole::MenuItem:
            return UIA_MenuItemControlTypeId;
        case AccessibleRole::List:
            return UIA_ListControlTypeId;
        case AccessibleRole::ListItem:
            return UIA_ListItemControlTypeId;
        case AccessibleRole::Header:
            return UIA_HeaderControlTypeId;
        case AccessibleRole::HeaderItem:
            return UIA_HeaderItemControlTypeId;
        case AccessibleRole::ComboBox:
            return UIA_ComboBoxControlTypeId;
        case AccessibleRole::Pane:
            break;
    }
    return UIA_PaneControlTypeId;
}

bool WindowScreenRect(AutomationHost* window, UiaRect* rect) {
    if (window == nullptr || rect == nullptr) {
        return false;
    }
    RECT client{};
    if (GetClientRect(window->Handle(), &client) == FALSE) {
        return false;
    }
    POINT origin{0, 0};
    if (ClientToScreen(window->Handle(), &origin) == FALSE) {
        return false;
    }
    rect->left = origin.x;
    rect->top = origin.y;
    rect->width = client.right;
    rect->height = client.bottom;
    return true;
}



// ITextProvider and ISelectionProvider both declare GetSelection(SAFEARRAY**),
// so a single provider object cannot implement both. The selection pattern is
// handed to this small adapter instead.
class SelectionProvider final : public ISelectionProvider {
public:
    SelectionProvider(
        AutomationHost* window,
        Element* element,
        IRawElementProviderFragmentRoot* root) noexcept
        : window_(window), element_(element), root_(root) {
        if (root_ != nullptr) {
            root_->AddRef();
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(ISelectionProvider) || iid == __uuidof(IUnknown)) {
            *object = static_cast<ISelectionProvider*>(this);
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
            if (root_ != nullptr) {
                root_->Release();
            }
            delete this;
        }
        return static_cast<ULONG>(remaining);
    }

    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** selection) override {
        if (selection == nullptr) {
            return E_INVALIDARG;
        }
        *selection = nullptr;
        if (element_ == nullptr) {
            return UIA_E_NOTSUPPORTED;
        }
        std::vector<Element*> items;
        element_->CollectAccessibilitySelection(items);
        SAFEARRAY* array = SafeArrayCreateVector(
            VT_UNKNOWN, 0, static_cast<ULONG>(items.size()));
        if (array == nullptr) {
            return E_OUTOFMEMORY;
        }
        for (LONG index = 0; index < static_cast<LONG>(items.size()); ++index) {
            IRawElementProviderSimple* provider = MakeElementProviderSimple(
                window_, items[static_cast<std::size_t>(index)], root_);
            if (provider == nullptr) {
                continue;
            }
            const HRESULT result = SafeArrayPutElement(
                array, &index, reinterpret_cast<void*>(provider));
            provider->Release();
            if (FAILED(result)) {
                SafeArrayDestroy(array);
                return result;
            }
        }
        *selection = array;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* multiple) override {
        if (multiple == nullptr) {
            return E_INVALIDARG;
        }
        *multiple = element_ != nullptr && element_->AccessibilityCanSelectMultiple()
            ? TRUE
            : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* required) override {
        if (required == nullptr) {
            return E_INVALIDARG;
        }
        *required = element_ != nullptr && element_->AccessibilityIsSelectionRequired()
            ? TRUE
            : FALSE;
        return S_OK;
    }

private:
    AutomationHost* window_ = nullptr;
    Element* element_ = nullptr;
    IRawElementProviderFragmentRoot* root_ = nullptr;
    LONG references_ = 1;
};

class ElementProvider final : public IRawElementProviderSimple,
                              public IRawElementProviderFragment,
                              public IInvokeProvider,
                              public IToggleProvider,
                              public IValueProvider,
                              public IRangeValueProvider,
                              public IScrollProvider,
                              public ITextProvider,
                              public ISelectionItemProvider {
public:
    ElementProvider(
        AutomationHost* window,
        Element* element,
        IRawElementProviderFragmentRoot* root) noexcept
        : window_(window), element_(element), root_(root) {
        if (root_ != nullptr) {
            root_->AddRef();
        }
        TrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this), window);
    }

    ~ElementProvider() {
        UntrackAutomationProvider(static_cast<IRawElementProviderSimple*>(this));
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
        } else if (iid == __uuidof(IInvokeProvider) &&
                   element_ != nullptr && element_->HasAccessibilityInvoke()) {
            *object = static_cast<IInvokeProvider*>(this);
        } else if (iid == __uuidof(IToggleProvider) &&
                   element_ != nullptr && element_->HasAccessibilityToggle()) {
            *object = static_cast<IToggleProvider*>(this);
        } else if (iid == __uuidof(IValueProvider) &&
                   element_ != nullptr && element_->HasAccessibilityValue()) {
            *object = static_cast<IValueProvider*>(this);
        } else if (iid == __uuidof(IRangeValueProvider) &&
                   element_ != nullptr && element_->HasAccessibilityRange()) {
            *object = static_cast<IRangeValueProvider*>(this);
        } else if (iid == __uuidof(IScrollProvider) &&
                   element_ != nullptr && element_->HasAccessibilityScroll()) {
            *object = static_cast<IScrollProvider*>(this);
        } else if (iid == __uuidof(ITextProvider) &&
                   element_ != nullptr && element_->HasAccessibilityText()) {
            *object = static_cast<ITextProvider*>(this);
        } else if (iid == __uuidof(ISelectionItemProvider) &&
                   element_ != nullptr && element_->HasAccessibilitySelectionItem()) {
            *object = static_cast<ISelectionItemProvider*>(this);
        } else if (iid == __uuidof(ISelectionProvider) &&
                   element_ != nullptr && element_->HasAccessibilitySelection()) {
            // ITextProvider and ISelectionProvider both declare
            // GetSelection(SAFEARRAY**), so the selection pattern gets its own
            // small object instead of sharing this multiple-inheritance class.
            *object = static_cast<ISelectionProvider*>(
                new SelectionProvider(window_, element_, root_));
            return S_OK;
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
            if (root_ != nullptr) {
                root_->Release();
            }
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

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (element_ == nullptr) {
            return S_OK;
        }
        if (pattern == UIA_InvokePatternId && element_->HasAccessibilityInvoke()) {
            *provider = static_cast<IUnknown*>(static_cast<IInvokeProvider*>(this));
        } else if (pattern == UIA_TogglePatternId && element_->HasAccessibilityToggle()) {
            *provider = static_cast<IUnknown*>(static_cast<IToggleProvider*>(this));
        } else if (pattern == UIA_ValuePatternId && element_->HasAccessibilityValue()) {
            *provider = static_cast<IUnknown*>(static_cast<IValueProvider*>(this));
        } else if (pattern == UIA_RangeValuePatternId && element_->HasAccessibilityRange()) {
            *provider = static_cast<IUnknown*>(static_cast<IRangeValueProvider*>(this));
        } else if (pattern == UIA_ScrollPatternId && element_->HasAccessibilityScroll()) {
            *provider = static_cast<IUnknown*>(static_cast<IScrollProvider*>(this));
        } else if (pattern == UIA_TextPatternId && element_->HasAccessibilityText()) {
            *provider = static_cast<IUnknown*>(static_cast<ITextProvider*>(this));
        } else if (pattern == UIA_SelectionItemPatternId &&
                   element_->HasAccessibilitySelectionItem()) {
            *provider = static_cast<IUnknown*>(static_cast<ISelectionItemProvider*>(this));
        } else if (pattern == UIA_SelectionPatternId &&
                   element_->HasAccessibilitySelection()) {
            *provider = static_cast<IUnknown*>(
                new SelectionProvider(window_, element_, root_));
            return S_OK;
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
        if (element_ == nullptr) {
            return S_OK;
        }
        switch (property) {
            case UIA_NamePropertyId:
                VariantString(value, element_->AccessibilityName());
                break;
            case UIA_ControlTypePropertyId:
                VariantInt(value, static_cast<int>(ControlTypeForRole(element_->AccessibilityRole())));
                break;
            case UIA_ValueValuePropertyId:
                if (element_->HasAccessibilityValue()) {
                    VariantString(value, element_->AccessibilityValue());
                }
                break;
            case UIA_ToggleToggleStatePropertyId:
                if (element_->HasAccessibilityToggle()) {
                    VariantInt(
                        value,
                        element_->AccessibilityToggleOn()
                            ? ToggleState_On
                            : ToggleState_Off);
                }
                break;
            case UIA_IsInvokePatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityInvoke());
                break;
            case UIA_IsTogglePatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityToggle());
                break;
            case UIA_IsValuePatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityValue());
                break;
            case UIA_IsRangeValuePatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityRange());
                break;
            case UIA_IsScrollPatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityScroll());
                break;
            case UIA_IsTextPatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilityText());
                break;
            case UIA_IsSelectionItemPatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilitySelectionItem());
                break;
            case UIA_SelectionItemIsSelectedPropertyId:
                if (element_->HasAccessibilitySelectionItem()) {
                    VariantBool(value, element_->AccessibilityIsSelected());
                }
                break;
            case UIA_IsSelectionPatternAvailablePropertyId:
                VariantBool(value, element_->HasAccessibilitySelection());
                break;
            case UIA_SelectionCanSelectMultiplePropertyId:
                if (element_->HasAccessibilitySelection()) {
                    VariantBool(value, element_->AccessibilityCanSelectMultiple());
                }
                break;
            case UIA_SelectionIsSelectionRequiredPropertyId:
                if (element_->HasAccessibilitySelection()) {
                    VariantBool(value, element_->AccessibilityIsSelectionRequired());
                }
                break;
            case UIA_RangeValueValuePropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantDouble(value, element_->AccessibilityRangeValue());
                }
                break;
            case UIA_RangeValueMinimumPropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantDouble(value, element_->AccessibilityRangeMinimum());
                }
                break;
            case UIA_RangeValueMaximumPropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantDouble(value, element_->AccessibilityRangeMaximum());
                }
                break;
            case UIA_RangeValueSmallChangePropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantDouble(value, element_->AccessibilityRangeSmallChange());
                }
                break;
            case UIA_RangeValueLargeChangePropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantDouble(value, element_->AccessibilityRangeLargeChange());
                }
                break;
            case UIA_RangeValueIsReadOnlyPropertyId:
                if (element_->HasAccessibilityRange()) {
                    VariantBool(value, element_->IsAccessibilityRangeReadOnly());
                }
                break;
            case UIA_ScrollHorizontalScrollPercentPropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantDouble(value, element_->AccessibilityHorizontalScrollPercent());
                }
                break;
            case UIA_ScrollVerticalScrollPercentPropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantDouble(value, element_->AccessibilityVerticalScrollPercent());
                }
                break;
            case UIA_ScrollHorizontalViewSizePropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantDouble(value, element_->AccessibilityHorizontalViewSize());
                }
                break;
            case UIA_ScrollVerticalViewSizePropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantDouble(value, element_->AccessibilityVerticalViewSize());
                }
                break;
            case UIA_ScrollHorizontallyScrollablePropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantBool(value, element_->AccessibilityHorizontallyScrollable());
                }
                break;
            case UIA_ScrollVerticallyScrollablePropertyId:
                if (element_->HasAccessibilityScroll()) {
                    VariantBool(value, element_->AccessibilityVerticallyScrollable());
                }
                break;
            case UIA_IsEnabledPropertyId:
                VariantBool(value, element_->IsEnabled());
                break;
            case UIA_IsKeyboardFocusablePropertyId:
                VariantBool(value, element_->IsFocusable());
                break;
            case UIA_HasKeyboardFocusPropertyId:
                VariantBool(
                    value,
                    window_ != nullptr && window_->FocusedElement() == element_);
                break;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
                VariantBool(value, true);
                break;
            case UIA_IsOffscreenPropertyId:
                VariantBool(value, element_->Bounds().IsEmpty());
                break;
            case UIA_AutomationIdPropertyId:
                VariantString(
                    value,
                    L"NopeUI." + std::to_wstring(RuntimeIdFor(element_)));
                break;
            case UIA_ClassNamePropertyId:
                VariantString(value, L"NopeUI.Control");
                break;
            case UIA_FrameworkIdPropertyId:
                VariantString(value, L"NopeUI");
                break;
            case UIA_ProcessIdPropertyId:
                VariantInt(value, static_cast<int>(GetCurrentProcessId()));
                break;
            case UIA_BoundingRectanglePropertyId: {
                UiaRect rect{};
                if (ElementScreenRect(window_, element_, &rect)) {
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
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(
        NavigateDirection direction,
        IRawElementProviderFragment** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (window_ == nullptr || element_ == nullptr) {
            return S_OK;
        }

        Element* parent = element_->Parent();
        if (parent != nullptr) {
            std::vector<Element*> siblings;
            parent->CollectChildren(siblings);
            auto current = std::find_if(
                siblings.begin(),
                siblings.end(),
                [this](Element* candidate) { return candidate == element_; });
            if (current != siblings.end()) {
                if (direction == NavigateDirection_NextSibling) {
                    ++current;
                    if (current != siblings.end()) {
                        *provider = MakeElementProvider(window_, *current, root_);
                    }
                } else if (direction == NavigateDirection_PreviousSibling &&
                           current != siblings.begin()) {
                    --current;
                    *provider = MakeElementProvider(window_, *current, root_);
                }
            }
        } else if (direction == NavigateDirection_PreviousSibling ||
                   direction == NavigateDirection_NextSibling) {
            return S_OK;
        }

        if (direction == NavigateDirection_Parent) {
            if (parent != nullptr) {
                *provider = MakeElementProvider(window_, parent, root_);
            } else if (root_ != nullptr) {
                root_->QueryInterface(
                    __uuidof(IRawElementProviderFragment),
                    reinterpret_cast<void**>(provider));
            }
            return S_OK;
        }

        if (direction == NavigateDirection_FirstChild ||
            direction == NavigateDirection_LastChild) {
            std::vector<Element*> children;
            element_->CollectChildren(children);
            if (!children.empty()) {
                Element* child = direction == NavigateDirection_FirstChild
                    ? children.front()
                    : children.back();
                *provider = MakeElementProvider(window_, child, root_);
            } else {
                std::vector<std::wstring> items;
                element_->CollectAccessibleMenuItems(items);
                if (!items.empty()) {
                    const std::size_t index = direction == NavigateDirection_FirstChild
                        ? 0
                        : items.size() - 1;
                    *provider = MakeMenuItemProvider(
                        window_, element_, index, items[index], root_);
                }
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = CreateRuntimeId(RuntimeIdFor(element_));
        return *runtime_id != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr) {
            return E_INVALIDARG;
        }
        UiaRect bounds{};
        ElementScreenRect(window_, element_, &bounds);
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
        if (window_ != nullptr && element_ != nullptr && element_->IsFocusable()) {
            window_->FocusFromAccessibility(element_);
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
        if (element_ == nullptr || !element_->HasAccessibilityInvoke()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->InvokeAccessibility();
        if (window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 0);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* state) override {
        if (state == nullptr) {
            return E_INVALIDARG;
        }
        if (element_ == nullptr || !element_->HasAccessibilityToggle()) {
            *state = ToggleState_Indeterminate;
        } else {
            *state = element_->AccessibilityToggleOn()
                ? ToggleState_On
                : ToggleState_Off;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Toggle() override {
        if (element_ == nullptr || !element_->HasAccessibilityToggle()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->ToggleAccessibility();
        if (window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 1);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (selected == nullptr) {
            return E_INVALIDARG;
        }
        *selected = element_ != nullptr && element_->AccessibilityIsSelected()
            ? TRUE
            : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (container == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (element_ == nullptr) {
            return S_OK;
        }
        Element* owner = element_->AccessibilitySelectionContainer();
        if (owner != nullptr) {
            *container = MakeElementProviderSimple(window_, owner, root_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        if (element_ == nullptr || !element_->HasAccessibilitySelectionItem()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->SelectAccessibility();
        if (window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 2);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (element_ == nullptr || !element_->HasAccessibilitySelectionItem()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->AddToAccessibilitySelection();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (element_ == nullptr || !element_->HasAccessibilitySelectionItem()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->RemoveFromAccessibilitySelection();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        if (element_ == nullptr || value == nullptr) {
            return E_INVALIDARG;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        const bool applied = element_->SetAccessibilityValue(value);
        if (applied && window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 3);
        }
        return applied ? S_OK : E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        const std::wstring text = element_ != nullptr
            ? element_->AccessibilityValue()
            : std::wstring{};
        *value = SysAllocStringLen(
            text.c_str(),
            static_cast<UINT>(text.size()));
        return *value != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* read_only) override {
        if (read_only == nullptr) {
            return E_INVALIDARG;
        }
        if (element_ != nullptr && element_->HasAccessibilityRange()) {
            *read_only = element_->IsAccessibilityRangeReadOnly() ? TRUE : FALSE;
        } else {
            *read_only = FALSE;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetValue(double value) override {
        if (element_ == nullptr || !element_->HasAccessibilityRange()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        if (element_->IsAccessibilityRangeReadOnly()) {
            return UIA_E_NOTSUPPORTED;
        }
        const bool applied = element_->SetAccessibilityRangeValue(value);
        if (applied && window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 4);
        }
        return applied ? S_OK : E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE get_Value(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr ? element_->AccessibilityRangeValue() : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Maximum(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr ? element_->AccessibilityRangeMaximum() : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Minimum(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr ? element_->AccessibilityRangeMinimum() : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_LargeChange(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr ? element_->AccessibilityRangeLargeChange() : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SmallChange(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr ? element_->AccessibilityRangeSmallChange() : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Scroll(
        ScrollAmount horizontal_amount,
        ScrollAmount vertical_amount) override {
        if (element_ == nullptr || !element_->HasAccessibilityScroll()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        const double horizontal = ScrollDelta(horizontal_amount);
        const double vertical = ScrollDelta(vertical_amount);
        if (horizontal != 0.0) {
            element_->ScrollAccessibilityHorizontal(horizontal);
        }
        if (vertical != 0.0) {
            element_->ScrollAccessibilityVertical(vertical);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetScrollPercent(
        double horizontal_percent,
        double vertical_percent) override {
        if (element_ == nullptr || !element_->HasAccessibilityScroll()) {
            return UIA_E_NOTSUPPORTED;
        }
        if (!element_->IsEnabled()) {
            return UIA_E_ELEMENTNOTENABLED;
        }
        element_->SetAccessibilityScrollPercent(
            horizontal_percent,
            vertical_percent);
        if (window_ != nullptr) {
            window_->OnAccessibilityAction(element_, 5);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HorizontalScrollPercent(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr
            ? element_->AccessibilityHorizontalScrollPercent()
            : -1.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_VerticalScrollPercent(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr
            ? element_->AccessibilityVerticalScrollPercent()
            : -1.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HorizontalViewSize(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr
            ? element_->AccessibilityHorizontalViewSize()
            : 100.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_VerticalViewSize(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr
            ? element_->AccessibilityVerticalViewSize()
            : 100.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HorizontallyScrollable(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr && element_->AccessibilityHorizontallyScrollable()
            ? TRUE
            : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_VerticallyScrollable(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = element_ != nullptr && element_->AccessibilityVerticallyScrollable()
            ? TRUE
            : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** selection) override {
        if (selection == nullptr) {
            return E_INVALIDARG;
        }
        *selection = MakeRangeArray(MakeSelectionRange(window_, element_));
        return *selection != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE GetVisibleRanges(SAFEARRAY** ranges) override {
        if (ranges == nullptr) {
            return E_INVALIDARG;
        }
        *ranges = MakeRangeArray(MakeDocumentRange(window_, element_));
        return *ranges != nullptr ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE RangeFromChild(
        IRawElementProviderSimple*,
        ITextRangeProvider** range) override {
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        *range = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE RangeFromPoint(
        UiaPoint,
        ITextRangeProvider** range) override {
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        *range = MakeDocumentRange(window_, element_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_DocumentRange(ITextRangeProvider** range) override {
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        *range = MakeDocumentRange(window_, element_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SupportedTextSelection(
        SupportedTextSelection* selection) override {
        if (selection == nullptr) {
            return E_INVALIDARG;
        }
        *selection = SupportedTextSelection_Single;
        return S_OK;
    }

    static double ScrollDelta(ScrollAmount amount) noexcept {
        switch (amount) {
            case ScrollAmount_SmallIncrement:
                return 5.0;
            case ScrollAmount_LargeIncrement:
                return 20.0;
            case ScrollAmount_SmallDecrement:
                return -5.0;
            case ScrollAmount_LargeDecrement:
                return -20.0;
            case ScrollAmount_NoAmount:
            default:
                return 0.0;
        }
    }

    LONG references_ = 1;
    AutomationHost* window_ = nullptr;
    Element* element_ = nullptr;
    IRawElementProviderFragmentRoot* root_ = nullptr;
};

// Menu rows are painted text rather than elements, so each row gets a small
// provider that reports its own rectangle and forwards invoke or expand
// actions back to the owning control.

}  // namespace

namespace detail_automation {

IRawElementProviderFragment* MakeElementProvider(
    AutomationHost* window,
    Element* element,
    IRawElementProviderFragmentRoot* root) {
    return static_cast<IRawElementProviderFragment*>(
        new ElementProvider(window, element, root));
}

IRawElementProviderSimple* MakeElementProviderSimple(
    AutomationHost* window,
    Element* element,
    IRawElementProviderFragmentRoot* root) {
    return static_cast<IRawElementProviderSimple*>(new ElementProvider(window, element, root));
}

}  // namespace detail_automation

}  // namespace nopeui
