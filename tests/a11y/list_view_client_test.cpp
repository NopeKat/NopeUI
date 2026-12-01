// Real UI Automation client for the column header: create a hidden window with
// a three-column ListView, then check that the header and its items appear as
// Header and HeaderItem in the tree, in column order, with the column titles as
// their names. No foreground window is shown.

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
#include <windowsx.h>
#include <wrl/client.h>

#include <cmath>
#include <string>
#include <vector>

#include "nopeui/controls/list_view.h"
#include "nopeui/platform/window.h"

using Microsoft::WRL::ComPtr;

namespace {

ComPtr<IUIAutomationElement> FindByControlType(
    IUIAutomation* automation,
    IUIAutomationElement* parent,
    CONTROLTYPEID type) {
    VARIANT value{};
    value.vt = VT_I4;
    value.lVal = static_cast<LONG>(type);
    ComPtr<IUIAutomationCondition> condition;
    if (FAILED(automation->CreatePropertyCondition(
            UIA_ControlTypePropertyId, value, condition.GetAddressOf()))) {
        return nullptr;
    }
    ComPtr<IUIAutomationElement> found;
    parent->FindFirst(
        TreeScope_Descendants, condition.Get(), found.GetAddressOf());
    return found;
}

std::vector<ComPtr<IUIAutomationElement>> FindAllByControlType(
    IUIAutomation* automation,
    IUIAutomationElement* parent,
    CONTROLTYPEID type) {
    std::vector<ComPtr<IUIAutomationElement>> result;
    VARIANT value{};
    value.vt = VT_I4;
    value.lVal = static_cast<LONG>(type);
    ComPtr<IUIAutomationCondition> condition;
    if (FAILED(automation->CreatePropertyCondition(
            UIA_ControlTypePropertyId, value, condition.GetAddressOf()))) {
        return result;
    }
    ComPtr<IUIAutomationElementArray> array;
    if (FAILED(parent->FindAll(
            TreeScope_Descendants, condition.Get(), array.GetAddressOf()))) {
        return result;
    }
    int count = 0;
    array->get_Length(&count);
    for (int index = 0; index < count; ++index) {
        ComPtr<IUIAutomationElement> element;
        if (SUCCEEDED(array->GetElement(index, element.GetAddressOf()))) {
            result.push_back(std::move(element));
        }
    }
    return result;
}

std::wstring NameOf(IUIAutomationElement* element) {
    BSTR name = nullptr;
    if (element == nullptr || FAILED(element->get_CurrentName(&name)) ||
        name == nullptr) {
        return {};
    }
    std::wstring value(name);
    SysFreeString(name);
    return value;
}

}  // namespace

int main() {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    NOPEUI_CHECK(SUCCEEDED(initialized) || initialized == RPC_E_CHANGED_MODE);

    auto created = nopeui::Window::Create(480, 320, u"NopeUI UIA Columns");
    NOPEUI_CHECK(created.ok());
    auto window = std::move(created).value();

    auto view = nopeui::ListView::Create();
    view->SetRows(std::vector<nopeui::ListViewRow>{
        nopeui::ListViewRow{L"", L"", {L"Alpha", L"Ready", L"First"}},
        nopeui::ListViewRow{L"", L"", {L"Bravo", L"Done", L"Second"}}});
    view->SetColumns(std::vector<nopeui::ListViewColumn>{
        nopeui::ListViewColumn{L"Name", 120.0f},
        nopeui::ListViewColumn{L"Status", 0.0f},
        nopeui::ListViewColumn{L"Detail", 0.0f}});
    window->SetContent(view);

    ComPtr<IUIAutomation> automation;
    NOPEUI_CHECK(SUCCEEDED(CoCreateInstance(
        CLSID_CUIAutomation,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(automation.GetAddressOf()))));

    ComPtr<IUIAutomationElement> root;
    NOPEUI_CHECK(SUCCEEDED(automation->ElementFromHandle(
        window->Handle(), root.GetAddressOf())));
    NOPEUI_CHECK(root != nullptr);

    ComPtr<IUIAutomationElement> list =
        FindByControlType(automation.Get(), root.Get(), UIA_ListControlTypeId);
    NOPEUI_CHECK(list != nullptr);

    ComPtr<IUIAutomationElement> header =
        FindByControlType(automation.Get(), list.Get(), UIA_HeaderControlTypeId);
    NOPEUI_CHECK(header != nullptr);

    auto header_items = FindAllByControlType(
        automation.Get(), header.Get(), UIA_HeaderItemControlTypeId);
    NOPEUI_CHECK(header_items.size() == 3);
    NOPEUI_CHECK(NameOf(header_items[0].Get()) == L"Name");
    NOPEUI_CHECK(NameOf(header_items[1].Get()) == L"Status");
    NOPEUI_CHECK(NameOf(header_items[2].Get()) == L"Detail");

    // The rows are still reachable next to the header.
    auto rows = FindAllByControlType(
        automation.Get(), list.Get(), UIA_ListItemControlTypeId);
    NOPEUI_CHECK(rows.size() == 2);
    NOPEUI_CHECK(NameOf(rows[0].Get()) == L"Alpha");

    // The header strip itself carries no name, so a reader announces the items
    // rather than an unlabelled container.
    NOPEUI_CHECK(NameOf(header.Get()).empty());

    // Over a separator the window shows the horizontal resize pointer, so a
    // drag that changes a column width looks like one.
    const float separator_x = view->ColumnOffsets()[1];
    const LPARAM position = MAKELPARAM(
        static_cast<int>(std::lround(separator_x * window->DpiScale())),
        static_cast<int>(std::lround(4.0f * window->DpiScale())));
    SendMessageW(window->Handle(), WM_MOUSEMOVE, 0, position);
    SendMessageW(
        window->Handle(),
        WM_SETCURSOR,
        reinterpret_cast<WPARAM>(window->Handle()),
        MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    NOPEUI_CHECK(GetCursor() == LoadCursorA(nullptr, IDC_SIZEWE));

    // Away from a separator the pointer goes back to the arrow.
    SendMessageW(
        window->Handle(),
        WM_MOUSEMOVE,
        0,
        MAKELPARAM(
            static_cast<int>(std::lround((separator_x + 40.0f) * window->DpiScale())),
            static_cast<int>(std::lround(4.0f * window->DpiScale()))));
    SendMessageW(
        window->Handle(),
        WM_SETCURSOR,
        reinterpret_cast<WPARAM>(window->Handle()),
        MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    NOPEUI_CHECK(GetCursor() == LoadCursorA(nullptr, IDC_ARROW));

    window->Close();
    if (SUCCEEDED(initialized)) {
        CoUninitialize();
    }
    return 0;
}
