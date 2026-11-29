#ifndef NOPEUI_A11Y_AUTOMATION_INTERNAL_H_
#define NOPEUI_A11Y_AUTOMATION_INTERNAL_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <oleauto.h>
#include <uiautomation.h>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "nopeui/a11y/automation.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Scaffolding shared by the window provider unit and the element provider
// unit: variant helpers, the provider registry and provider factories.
namespace detail_automation {

inline void VariantString(VARIANT* value, const std::wstring& text) {
    VariantInit(value);
    value->vt = VT_BSTR;
    value->bstrVal = SysAllocStringLen(text.c_str(), static_cast<UINT>(text.size()));
}

inline void VariantInt(VARIANT* value, int number) {
    VariantInit(value);
    value->vt = VT_I4;
    value->lVal = number;
}

inline void VariantDouble(VARIANT* value, double number) {
    VariantInit(value);
    value->vt = VT_R8;
    value->dblVal = number;
}

inline void VariantBool(VARIANT* value, bool flag) {
    VariantInit(value);
    value->vt = VT_BOOL;
    value->boolVal = flag ? VARIANT_TRUE : VARIANT_FALSE;
}

inline void VariantRect(VARIANT* value, const UiaRect& rect) {
    VariantInit(value);
    SAFEARRAY* array = SafeArrayCreateVector(VT_R8, 0, 4);
    if (array == nullptr) {
        return;
    }
    double coordinates[4] = {rect.left, rect.top, rect.width, rect.height};
    for (LONG index = 0; index < 4; ++index) {
        if (FAILED(SafeArrayPutElement(array, &index, &coordinates[index]))) {
            SafeArrayDestroy(array);
            return;
        }
    }
    value->vt = VT_ARRAY | VT_R8;
    value->parray = array;
}

inline SAFEARRAY* CreateRuntimeId(int identifier) {
    SAFEARRAY* array = SafeArrayCreateVector(VT_I4, 0, 2);
    if (array == nullptr) {
        return nullptr;
    }
    int values[2] = {UiaAppendRuntimeId, identifier};
    for (LONG index = 0; index < 2; ++index) {
        if (FAILED(SafeArrayPutElement(array, &index, &values[index]))) {
            SafeArrayDestroy(array);
            return nullptr;
        }
    }
    return array;
}

inline bool ElementScreenRect(AutomationHost* window, Element* element, UiaRect* rect) {
    if (window == nullptr || element == nullptr || rect == nullptr) {
        return false;
    }
    POINT origin{0, 0};
    if (ClientToScreen(window->Handle(), &origin) == FALSE) {
        return false;
    }
    const Rect bounds = element->Bounds();
    rect->left = static_cast<double>(origin.x) + bounds.x;
    rect->top = static_cast<double>(origin.y) + bounds.y;
    rect->width = bounds.width;
    rect->height = bounds.height;
    return true;
}

inline bool ElementLocalScreenRect(
    AutomationHost* window,
    Element* element,
    const Rect& local,
    UiaRect* rect) {
    if (local.IsEmpty() || rect == nullptr) {
        return false;
    }
    UiaRect origin{};
    if (!ElementScreenRect(window, element, &origin)) {
        return false;
    }
    rect->left = origin.left + local.x;
    rect->top = origin.top + local.y;
    rect->width = local.width;
    rect->height = local.height;
    return true;
}

inline int RuntimeIdFor(Element* element) {
    return static_cast<int>(
        reinterpret_cast<std::uintptr_t>(element) & 0x7fffffffU);
}

inline bool WindowScreenRect(AutomationHost* window, UiaRect* rect) {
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

struct TrackedAutomationProvider {
    IRawElementProviderSimple* provider = nullptr;
    AutomationHost* window = nullptr;
};

// Function-local statics in inline functions yield one instance per program,
// so the registry stays shared between the two provider units.
inline std::mutex& AutomationProviderMutex() {
    static std::mutex mutex;
    return mutex;
}

inline std::vector<TrackedAutomationProvider>& TrackedAutomationProviders() {
    static std::vector<TrackedAutomationProvider> providers;
    return providers;
}

inline void TrackAutomationProvider(
    IRawElementProviderSimple* provider,
    AutomationHost* window) {
    if (provider == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(AutomationProviderMutex());
    TrackedAutomationProviders().push_back(TrackedAutomationProvider{provider, window});
}

inline void UntrackAutomationProvider(const IRawElementProviderSimple* provider) {
    std::lock_guard<std::mutex> lock(AutomationProviderMutex());
    auto& providers = TrackedAutomationProviders();
    providers.erase(
        std::remove_if(
            providers.begin(),
            providers.end(),
            [provider](const TrackedAutomationProvider& entry) {
                return entry.provider == provider;
            }),
        providers.end());
}

inline void DisconnectAutomationProviders(AutomationHost* window) {
    std::vector<IRawElementProviderSimple*> providers;
    {
        std::lock_guard<std::mutex> lock(AutomationProviderMutex());
        for (const auto& entry : TrackedAutomationProviders()) {
            if (entry.window == window) {
                providers.push_back(entry.provider);
            }
        }
        TrackedAutomationProviders().erase(
            std::remove_if(
                TrackedAutomationProviders().begin(),
                TrackedAutomationProviders().end(),
                [window](const TrackedAutomationProvider& entry) {
                    return entry.window == window;
                }),
            TrackedAutomationProviders().end());
    }
    for (IRawElementProviderSimple* provider : providers) {
        // UIA marshals to this thread, so no callback is running now; this
        // invalidates any client-held reference before the window dies.
        UiaDisconnectProvider(provider);
    }
}

// Defined by the element provider unit.
IRawElementProviderFragment* MakeElementProvider(
    AutomationHost* window,
    Element* element,
    IRawElementProviderFragmentRoot* root);
IRawElementProviderSimple* MakeElementProviderSimple(
    AutomationHost* window,
    Element* element,
    IRawElementProviderFragmentRoot* root);
IRawElementProviderFragment* MakeMenuItemProvider(
    AutomationHost* window,
    Element* owner,
    std::size_t index,
    std::wstring name,
    IRawElementProviderFragmentRoot* root);

// Defined by the text range unit.
ITextRangeProvider* MakeDocumentRange(AutomationHost* window, Element* element);
ITextRangeProvider* MakeSelectionRange(AutomationHost* window, Element* element);
SAFEARRAY* MakeRangeArray(ITextRangeProvider* range);

}  // namespace detail_automation
}  // namespace nopeui

#endif  // NOPEUI_A11Y_AUTOMATION_INTERNAL_H_
