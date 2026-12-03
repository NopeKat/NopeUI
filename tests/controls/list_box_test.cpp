// ListBox selection, keyboard navigation and the SelectionItem accessibility
// contract. The list runs over the virtualizing panel, so only a few rows may
// have containers at any time.

#include "../test_check.h"

#include <cstddef>
#include <string>
#include <vector>

#include <Windows.h>

#include "nopeui/controls/list_box.h"
#include "nopeui/controls/list_box_item.h"
#include "nopeui/controls/scroll_viewer.h"

namespace {

std::vector<std::wstring> MakeItems(std::size_t count) {
    std::vector<std::wstring> items;
    items.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        items.push_back(L"Item " + std::to_wstring(index));
    }
    return items;
}

}  // namespace

int main() {
    // Selecting before the first layout must not scroll: with no viewport the
    // "scroll into view" math would push the selected row out of sight.
    {
        auto early = nopeui::ListBox::Create();
        early->SetItemHeight(32.0f);
        early->SetItems(MakeItems(10));
        early->SetSelectedIndex(0);
        NOPEUI_CHECK(early->ScrollOffset() == 0.0f);
    }

    auto list = nopeui::ListBox::Create();
    nopeui::Element* list_element = list.Get();
    list->SetItemHeight(32.0f);
    list->SetItems(MakeItems(1000));
    list->Measure(nopeui::Size{400.0f, 300.0f});
    list->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 300.0f});

    NOPEUI_CHECK(list->ItemCount() == 1000);
    NOPEUI_CHECK(list->SelectedIndex() == nopeui::kNoItemIndex);
    NOPEUI_CHECK(list->ContainerFor(0) != nullptr);
    NOPEUI_CHECK(list->ContainerFor(500) == nullptr);
    NOPEUI_CHECK(list->ContainerFor(0)->TypeName() == L"ListBoxItem");

    std::size_t changed = nopeui::kNoItemIndex;
    list->SetOnSelectionChanged(
        [&changed](std::size_t index) { changed = index; });
    list->SetSelectedIndex(5);
    NOPEUI_CHECK(changed == 5);
    NOPEUI_CHECK(list->SelectedIndex() == 5);
    auto* item = static_cast<nopeui::ListBoxItem*>(list->ContainerFor(5));
    NOPEUI_CHECK(item != nullptr);
    NOPEUI_CHECK(item->IsSelected());
    NOPEUI_CHECK(!static_cast<nopeui::ListBoxItem*>(list->ContainerFor(0))->IsSelected());

    // Container text is bound from the item list.
    NOPEUI_CHECK(item->Text() == L"Item 5");
    list->SetItemText(5, L"Renamed");
    NOPEUI_CHECK(item->Text() == L"Renamed");

    // A row can carry its own type size and weight, so one list can mix a
    // section header with smaller rows.
    float size = 0.0f;
    bool bold = false;
    nopeui::PropertyValue value;
    NOPEUI_CHECK(item->GetProperty(L"FontSize", &value));
    NOPEUI_CHECK(value.AsFloat(&size));
    NOPEUI_CHECK(size == 14.0f);
    NOPEUI_CHECK(item->SetProperty(L"FontSize", nopeui::PropertyValue(12.0f)));
    NOPEUI_CHECK(item->GetProperty(L"FontSize", &value));
    NOPEUI_CHECK(value.AsFloat(&size) && size == 12.0f);
    NOPEUI_CHECK(!item->SetProperty(L"FontSize", nopeui::PropertyValue(-1.0f)));
    NOPEUI_CHECK(item->GetProperty(L"FontBold", &value));
    NOPEUI_CHECK(value.AsBool(&bold) && !bold);
    NOPEUI_CHECK(item->SetProperty(L"FontBold", nopeui::PropertyValue(true)));
    NOPEUI_CHECK(item->GetProperty(L"FontBold", &value));
    NOPEUI_CHECK(value.AsBool(&bold) && bold);

    // Keyboard navigation from the list itself.
    NOPEUI_CHECK(list_element->OnKeyDown(VK_DOWN));
    NOPEUI_CHECK(list->SelectedIndex() == 6);
    NOPEUI_CHECK(list_element->OnKeyDown(VK_HOME));
    NOPEUI_CHECK(list->SelectedIndex() == 0);
    NOPEUI_CHECK(list_element->OnKeyDown(VK_END));
    NOPEUI_CHECK(list->SelectedIndex() == 999);
    NOPEUI_CHECK(list->ScrollOffset() > 0.0f);

    // Arrow keys on an item forward to the owner.
    list->SetSelectedIndex(2);
    auto* row = static_cast<nopeui::ListBoxItem*>(list->ContainerFor(2));
    NOPEUI_CHECK(row != nullptr);
    nopeui::Element* row_element = row;
    NOPEUI_CHECK(row_element->OnKeyDown(VK_DOWN));
    NOPEUI_CHECK(list->SelectedIndex() == 3);
    NOPEUI_CHECK(row_element->OnKeyDown(VK_UP));
    NOPEUI_CHECK(list->SelectedIndex() == 2);

    // Pointer activation selects the row.
    const nopeui::Point point{
        row->Bounds().x + 8.0f, row->Bounds().y + 8.0f};
    row_element->OnPointerDown(point);
    row_element->OnPointerUp(point);
    NOPEUI_CHECK(list->SelectedIndex() == 2);

    // SelectionItem accessibility: role, name, state, container and actions.
    NOPEUI_CHECK(row_element->AccessibilityRole() == nopeui::AccessibleRole::ListItem);
    NOPEUI_CHECK(row_element->AccessibilityName() == L"Item 2");
    NOPEUI_CHECK(row_element->HasAccessibilitySelectionItem());
    NOPEUI_CHECK(row_element->AccessibilityIsSelected());
    NOPEUI_CHECK(row_element->AccessibilitySelectionContainer() == list_element);

    nopeui::Element* other = list->ContainerFor(3);
    NOPEUI_CHECK(other != nullptr);
    other->SelectAccessibility();
    NOPEUI_CHECK(list->SelectedIndex() == 3);
    NOPEUI_CHECK(other->AccessibilityIsSelected());
    NOPEUI_CHECK(!row_element->AccessibilityIsSelected());

    other->RemoveFromAccessibilitySelection();
    NOPEUI_CHECK(list->SelectedIndex() == nopeui::kNoItemIndex);

    other->AddToAccessibilitySelection();
    NOPEUI_CHECK(list->SelectedIndex() == 3);

    list->ClearSelection();
    NOPEUI_CHECK(list->SelectedIndex() == nopeui::kNoItemIndex);

    // Shrinking the list clamps the selection and realizes nothing extra.
    list->SetSelectedIndex(900);
    list->SetItemCount(10);
    NOPEUI_CHECK(list->ItemCount() == 10);
    NOPEUI_CHECK(list->SelectedIndex() == nopeui::kNoItemIndex);

    // The list role and name are what the provider reports.
    NOPEUI_CHECK(list_element->AccessibilityRole() == nopeui::AccessibleRole::List);
    NOPEUI_CHECK(list_element->HasAccessibilitySelection());
    std::vector<nopeui::Element*> selected;
    list->SetSelectedIndex(2);
    list_element->CollectAccessibilitySelection(selected);
    NOPEUI_CHECK(selected.size() == 1);
    NOPEUI_CHECK(selected[0] == list->ContainerFor(2));

    // External scroll mode: a ScrollViewer owns the offset and the wheel while
    // the list still realizes only the rows in the viewport.
    {
        auto viewer = nopeui::ScrollViewer::Create();
        auto hosted = nopeui::ListBox::Create();
        hosted->SetItemHeight(32.0f);
        hosted->SetExternalScroll(true);
        hosted->SetItems(MakeItems(1000));
        viewer->SetChild(hosted);
        viewer->Measure(nopeui::Size{400.0f, 300.0f});
        viewer->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 300.0f});

        NOPEUI_CHECK(hosted->Bounds().height == 32000.0f);
        NOPEUI_CHECK(hosted->ContainerFor(0) != nullptr);
        NOPEUI_CHECK(hosted->ContainerFor(500) == nullptr);

        viewer->SetVerticalOffset(3200.0f);
        viewer->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 300.0f});
        NOPEUI_CHECK(hosted->ContainerFor(100) != nullptr);
        NOPEUI_CHECK(hosted->ContainerFor(0) == nullptr);

        hosted->SetSelectedIndex(900);
        NOPEUI_CHECK(viewer->VerticalOffset() > 25000.0f);
        NOPEUI_CHECK(hosted->ContainerFor(900) != nullptr);

        const float before = viewer->VerticalOffset();
        nopeui::Element* viewer_element = viewer.Get();
        viewer_element->OnWheel(-120);
        NOPEUI_CHECK(viewer->VerticalOffset() > before);
    }

    return 0;
}
