// Real UI Automation client for the Scroll pattern: find a named ScrollViewer,
// ask for the Scroll pattern, drive SetScrollPercent and the incremental
// Scroll amounts, then check the resulting offsets.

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

#include <cmath>
#include <string>
#include <vector>

#include "nopeui/controls/border.h"
#include "nopeui/controls/list_box.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/platform/window.h"

using Microsoft::WRL::ComPtr;

namespace {

// The provider multiplies and divides a percent to reach an offset, so the
// result can differ from the direct product by a rounding step.
bool NearlyEqual(float left, float right) {
    return std::fabs(left - right) <= 1.0f;
}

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

    // Incremental Scroll moves by a fixed share of the whole scrollable range:
    // 5 percent for a small step and 20 percent for a large one. The range
    // itself comes from the pattern, where 100 percent is the last offset.
    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, 100.0)));
    const float full = viewer->VerticalOffset();
    NOPEUI_CHECK(full > 0.0f);
    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, 0.0)));
    NOPEUI_CHECK(viewer->VerticalOffset() == 0.0f);

    NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
        ScrollAmount_NoAmount, ScrollAmount_SmallIncrement)));
    NOPEUI_CHECK(NearlyEqual(viewer->VerticalOffset(), full * 0.05f));
    double step_percent = -1.0;
    NOPEUI_CHECK(SUCCEEDED(scroll->get_CurrentVerticalScrollPercent(&step_percent)));
    NOPEUI_CHECK(step_percent > 4.0 && step_percent < 6.0);

    NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
        ScrollAmount_NoAmount, ScrollAmount_LargeIncrement)));
    NOPEUI_CHECK(NearlyEqual(viewer->VerticalOffset(), full * 0.25f));

    NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
        ScrollAmount_NoAmount, ScrollAmount_SmallDecrement)));
    NOPEUI_CHECK(NearlyEqual(viewer->VerticalOffset(), full * 0.20f));

    // A horizontal step on a viewer that only scrolls vertically leaves the
    // offset alone and still succeeds.
    NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
        ScrollAmount_SmallIncrement, ScrollAmount_NoAmount)));
    NOPEUI_CHECK(NearlyEqual(viewer->VerticalOffset(), full * 0.20f));

    // Decrementing past the top stops at zero rather than going negative.
    for (int step = 0; step < 4; ++step) {
        NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
            ScrollAmount_NoAmount, ScrollAmount_LargeDecrement)));
    }
    NOPEUI_CHECK(viewer->VerticalOffset() == 0.0f);

    // Incrementing past the bottom stops at the last offset.
    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, 100.0)));
    const float bottom = viewer->VerticalOffset();
    NOPEUI_CHECK(NearlyEqual(bottom, full));
    NOPEUI_CHECK(SUCCEEDED(scroll->Scroll(
        ScrollAmount_NoAmount, ScrollAmount_LargeIncrement)));
    NOPEUI_CHECK(viewer->VerticalOffset() == bottom);

    NOPEUI_CHECK(SUCCEEDED(scroll->SetScrollPercent(
        UIA_ScrollPatternNoScroll, UIA_ScrollPatternNoScroll)));
    NOPEUI_CHECK(viewer->VerticalOffset() == bottom);

    // A child wider than the viewport turns on the horizontal axis, and the
    // pattern drives that offset in percent and in increments.
    auto wide_created =
        nopeui::Window::Create(400, 300, u"NopeUI UIA HScroll");
    NOPEUI_CHECK(wide_created.ok());
    auto wide_window = std::move(wide_created).value();
    auto wide_content = nopeui::Border::Create();
    NOPEUI_CHECK(wide_content->SetProperty(
        L"Width", nopeui::PropertyValue(1200.0f)));
    // Shorter than the viewport on purpose: the horizontal bar takes a slice of
    // the height, and a content height equal to the window height would turn the
    // vertical axis on at some DPI scales.
    NOPEUI_CHECK(wide_content->SetProperty(
        L"Height", nopeui::PropertyValue(200.0f)));
    auto wide_viewer = nopeui::ScrollViewer::Create();
    wide_viewer->SetAccessibilityName(L"Wide scroller");
    wide_viewer->SetChild(wide_content);
    wide_window->SetContent(wide_viewer);

    ComPtr<IUIAutomationElement> wide_root;
    NOPEUI_CHECK(SUCCEEDED(automation->ElementFromHandle(
        wide_window->Handle(), wide_root.GetAddressOf())));
    ComPtr<IUIAutomationElement> wide_element =
        FindByName(automation.Get(), wide_root.Get(), L"Wide scroller");
    NOPEUI_CHECK(wide_element != nullptr);
    ComPtr<IUnknown> wide_pattern;
    NOPEUI_CHECK(SUCCEEDED(wide_element->GetCurrentPattern(
        UIA_ScrollPatternId, wide_pattern.GetAddressOf())));
    ComPtr<IUIAutomationScrollPattern> wide_scroll;
    NOPEUI_CHECK(SUCCEEDED(wide_pattern.As(&wide_scroll)));

    BOOL horizontally = FALSE;
    NOPEUI_CHECK(SUCCEEDED(
        wide_scroll->get_CurrentHorizontallyScrollable(&horizontally)));
    NOPEUI_CHECK(horizontally);
    BOOL wide_vertical = TRUE;
    NOPEUI_CHECK(SUCCEEDED(
        wide_scroll->get_CurrentVerticallyScrollable(&wide_vertical)));
    NOPEUI_CHECK(!wide_vertical);

    NOPEUI_CHECK(SUCCEEDED(wide_scroll->SetScrollPercent(
        50.0, UIA_ScrollPatternNoScroll)));
    NOPEUI_CHECK(wide_viewer->HorizontalOffset() > 0.0f);
    double wide_percent = -1.0;
    NOPEUI_CHECK(SUCCEEDED(
        wide_scroll->get_CurrentHorizontalScrollPercent(&wide_percent)));
    NOPEUI_CHECK(wide_percent > 40.0 && wide_percent < 60.0);

    NOPEUI_CHECK(SUCCEEDED(wide_scroll->SetScrollPercent(
        0.0, UIA_ScrollPatternNoScroll)));
    NOPEUI_CHECK(wide_viewer->HorizontalOffset() == 0.0f);
    NOPEUI_CHECK(SUCCEEDED(wide_scroll->SetScrollPercent(
        100.0, UIA_ScrollPatternNoScroll)));
    const float wide_full = wide_viewer->HorizontalOffset();
    NOPEUI_CHECK(wide_full > 0.0f);
    NOPEUI_CHECK(SUCCEEDED(wide_scroll->SetScrollPercent(
        0.0, UIA_ScrollPatternNoScroll)));

    NOPEUI_CHECK(SUCCEEDED(wide_scroll->Scroll(
        ScrollAmount_SmallIncrement, ScrollAmount_NoAmount)));
    NOPEUI_CHECK(NearlyEqual(wide_viewer->HorizontalOffset(), wide_full * 0.05f));
    NOPEUI_CHECK(SUCCEEDED(wide_scroll->Scroll(
        ScrollAmount_LargeIncrement, ScrollAmount_NoAmount)));
    NOPEUI_CHECK(NearlyEqual(wide_viewer->HorizontalOffset(), wide_full * 0.25f));
    NOPEUI_CHECK(SUCCEEDED(wide_scroll->Scroll(
        ScrollAmount_SmallDecrement, ScrollAmount_NoAmount)));
    NOPEUI_CHECK(NearlyEqual(wide_viewer->HorizontalOffset(), wide_full * 0.20f));

    wide_window->Close();

    window->Close();
    if (SUCCEEDED(initialized)) {
        CoUninitialize();
    }
    return 0;
}
