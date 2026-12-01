// A real UI Automation client, not the provider unit surface: create a hidden
// window with a ListBox, ask IUIAutomation for the list and its items, then
// drive SelectionItem and read Selection back. No foreground window is shown.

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

}  // namespace

int main() {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    NOPEUI_CHECK(SUCCEEDED(initialized) || initialized == RPC_E_CHANGED_MODE);

    auto created = nopeui::Window::Create(400, 320, u"NopeUI UIA List");
    NOPEUI_CHECK(created.ok());
    auto window = std::move(created).value();

    auto list = nopeui::ListBox::Create();
    list->SetItemHeight(32.0f);
    list->SetItems({L"Alpha", L"Bravo", L"Charlie"});
    list->SetSelectedIndex(0);
    window->SetContent(list);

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

    ComPtr<IUIAutomationElement> list_element =
        FindByControlType(automation.Get(), root.Get(), UIA_ListControlTypeId);
    NOPEUI_CHECK(list_element != nullptr);

    ComPtr<IUnknown> pattern;
    NOPEUI_CHECK(SUCCEEDED(list_element->GetCurrentPattern(
        UIA_SelectionPatternId, pattern.GetAddressOf())));
    ComPtr<IUIAutomationSelectionPattern> selection;
    NOPEUI_CHECK(SUCCEEDED(pattern.As(&selection)));

    BOOL multiple = TRUE;
    BOOL required = TRUE;
    NOPEUI_CHECK(SUCCEEDED(selection->get_CurrentCanSelectMultiple(&multiple)));
    NOPEUI_CHECK(!multiple);
    NOPEUI_CHECK(SUCCEEDED(selection->get_CurrentIsSelectionRequired(&required)));
    NOPEUI_CHECK(!required);

    auto items = FindAllByControlType(
        automation.Get(), list_element.Get(), UIA_ListItemControlTypeId);
    NOPEUI_CHECK(items.size() == 3);
    BSTR first_name = nullptr;
    NOPEUI_CHECK(SUCCEEDED(items[0]->get_CurrentName(&first_name)));
    NOPEUI_CHECK(first_name != nullptr);
    NOPEUI_CHECK(std::wstring(first_name) == L"Alpha");
    SysFreeString(first_name);

    // SelectionItem.Select on the third row moves the list selection.
    ComPtr<IUnknown> item_pattern;
    NOPEUI_CHECK(SUCCEEDED(items[2]->GetCurrentPattern(
        UIA_SelectionItemPatternId, item_pattern.GetAddressOf())));
    ComPtr<IUIAutomationSelectionItemPattern> item_selection;
    NOPEUI_CHECK(SUCCEEDED(item_pattern.As(&item_selection)));
    NOPEUI_CHECK(SUCCEEDED(item_selection->Select()));
    NOPEUI_CHECK(list->SelectedIndex() == 2);

    BOOL selected = FALSE;
    NOPEUI_CHECK(SUCCEEDED(item_selection->get_CurrentIsSelected(&selected)));
    NOPEUI_CHECK(selected);

    // The container points back at the ListBox element.
    ComPtr<IUIAutomationElement> container;
    NOPEUI_CHECK(SUCCEEDED(item_selection->get_CurrentSelectionContainer(
        container.GetAddressOf())));
    NOPEUI_CHECK(container != nullptr);
    BSTR container_name = nullptr;
    NOPEUI_CHECK(SUCCEEDED(container->get_CurrentName(&container_name)));
    NOPEUI_CHECK(container_name != nullptr);
    NOPEUI_CHECK(std::wstring(container_name) == L"List");
    SysFreeString(container_name);

    ComPtr<IUIAutomationElementArray> current_selection;
    NOPEUI_CHECK(SUCCEEDED(selection->GetCurrentSelection(
        current_selection.GetAddressOf())));
    NOPEUI_CHECK(current_selection != nullptr);
    int selected_count = 0;
    NOPEUI_CHECK(SUCCEEDED(current_selection->get_Length(&selected_count)));
    NOPEUI_CHECK(selected_count == 1);

    window->Close();
    if (SUCCEEDED(initialized)) {
        CoUninitialize();
    }
    return 0;
}
