// Real UI Automation client for the Scroll pattern: find a named ScrollViewer,
// ask for the Scroll pattern and drive SetScrollPercent, then check the offset.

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
#include <wrl/client.h>

#include <string>
#include <vector>

#include "nopeui/controls/list_box.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/platform/window.h"

using Microsoft::WRL::ComPtr;

namespace {

std::vector<std::wstring> MakeItems(std::size_t count) {
    std::vector<std::wstring> items;
    items.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        items.push_back(L"Row " + std::to_wstring(index));
    }
    return items;
}

ComPtr<IUIAutomationElement> FindByName(
    IUIAutomation* automation,
    IUIAutomationElement* parent,
    const wchar_t* name) {
    VARIANT value{};
    value.vt = VT_BSTR;
    value.bstrVal = SysAllocString(name);
    ComPtr<IUIAutomationCondition> condition;
    const HRESULT created = automation->CreatePropertyCondition(
        UIA_NamePropertyId, value, condition.GetAddressOf());
    VariantClear(&value);
    if (FAILED(created)) {
        return nullptr;
    }
    ComPtr<IUIAutomationElement> found;
    parent->FindFirst(
        TreeScope_Descendants, condition.Get(), found.GetAddressOf());
    return found;
}

}  // namespace

int main() {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    NOPEUI_CHECK(SUCCEEDED(initialized) || initialized == RPC_E_CHANGED_MODE);

    auto created = nopeui::Window::Create(400, 300, u"NopeUI UIA Scroll");
    NOPEUI_CHECK(created.ok());
    auto window = std::move(created).value();

    auto list = nopeui::ListBox::Create();
    list->SetItemHeight(32.0f);
    list->SetExternalScroll(true);
    list->SetItems(MakeItems(1000));
    auto viewer = nopeui::ScrollViewer::Create();
    viewer->SetAccessibilityName(L"Scroller");
    viewer->SetChild(list);
    window->SetContent(viewer);

    ComPtr<IUIAutomation> automation;
    NOPEUI_CHECK(SUCCEEDED(CoCreateInstance(
        CLSID_CUIAutomation,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(automation.GetAddressOf()))));

    ComPtr<IUIAutomationElement> root;
    NOPEUI_CHECK(SUCCEEDED(automation->ElementFromHandle(
        window->Handle(), root.GetAddressOf())));
    ComPtr<IUIAutomationElement> scroller =
        FindByName(automation.Get(), root.Get(), L"Scroller");
    NOPEUI_CHECK(scroller != nullptr);

    ComPtr<IUnknown> pattern;
    NOPEUI_CHECK(SUCCEEDED(scroller->GetCurrentPattern(
        UIA_ScrollPatternId, pattern.GetAddressOf())));
    ComPtr<IUIAutomationScrollPattern> scroll;
    NOPEUI_CHECK(SUCCEEDED(pattern.As(&scroll)));

    BOOL vertical = FALSE;
    NOPEUI_CHECK(SUCCEEDED(scroll->get_CurrentVerticallyScrollable(&vertical)));
    NOPEUI_CHECK(vertical);

    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, 50.0)));
    const float half = viewer->VerticalOffset();
    NOPEUI_CHECK(half > 0.0f);

    double percent = -1.0;
    NOPEUI_CHECK(SUCCEEDED(scroll->get_CurrentVerticalScrollPercent(&percent)));
    NOPEUI_CHECK(percent > 40.0 && percent < 60.0);

    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, 0.0)));
    NOPEUI_CHECK(viewer->VerticalOffset() == 0.0f);

    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, UIA_ScrollPatternNoScroll)));
    NOPEUI_CHECK(viewer->VerticalOffset() == 0.0f);

    window->Close();
    if (SUCCEEDED(initialized)) {
        CoUninitialize();
    }
    return 0;
}
