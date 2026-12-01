// ListView always composes ScrollViewer with the external-scroll virtualizing
// panel, so a thousand rows keep a small realized set while selection scrolls.

#include "../test_check.h"

#include <cstddef>
#include <string>
#include <vector>

#include <Windows.h>

#include "nopeui/controls/list_view.h"

namespace {

std::vector<nopeui::ListViewRow> MakeRows(std::size_t count) {
    std::vector<nopeui::ListViewRow> rows;
    rows.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        rows.push_back(nopeui::ListViewRow{
            L"Row " + std::to_wstring(index),
            L"Detail " + std::to_wstring(index)});
    }
    return rows;
}

}  // namespace

int main() {
    auto view = nopeui::ListView::Create();
    nopeui::Element* view_element = view.Get();
    view->SetRowHeight(36.0f);
    view->SetRows(MakeRows(1000));
    view->Measure(nopeui::Size{500.0f, 300.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 500.0f, 300.0f});

    NOPEUI_CHECK(view->RowCount() == 1000);
    NOPEUI_CHECK(view->ContainerFor(0) != nullptr);
    NOPEUI_CHECK(view->ContainerFor(500) == nullptr);
    NOPEUI_CHECK(view->ContainerFor(0)->TypeName() == L"ListViewItem");

    std::size_t changed = nopeui::kNoItemIndex;
    view->SetOnSelectionChanged(
        [&changed](std::size_t index) { changed = index; });
    view->SetSelectedIndex(5);
    NOPEUI_CHECK(changed == 5);
    auto* row = static_cast<nopeui::ListViewItem*>(view->ContainerFor(5));
    NOPEUI_CHECK(row != nullptr);
    nopeui::Element* row_element = row;
    NOPEUI_CHECK(row->IsSelected());
    NOPEUI_CHECK(row_element->AccessibilityName() == L"Row 5");

    // Keyboard navigation and selection.
    NOPEUI_CHECK(view_element->OnKeyDown(VK_DOWN));
    NOPEUI_CHECK(view->SelectedIndex() == 6);
    NOPEUI_CHECK(view_element->OnKeyDown(VK_HOME));
    NOPEUI_CHECK(view->SelectedIndex() == 0);
    NOPEUI_CHECK(view_element->OnKeyDown(VK_END));
    NOPEUI_CHECK(view->SelectedIndex() == 999);
    NOPEUI_CHECK(view->ContainerFor(999) != nullptr);

    // Row updates reach the realized container.
    view->SetRow(999, nopeui::ListViewRow{L"Updated", L"Now"});
    auto* last = static_cast<nopeui::ListViewItem*>(view->ContainerFor(999));
    NOPEUI_CHECK(last != nullptr);
    nopeui::Element* last_element = last;
    NOPEUI_CHECK(last_element->AccessibilityName() == L"Updated");

    // SelectionItem hooks and the list-level Selection contract.
    NOPEUI_CHECK(last_element->HasAccessibilitySelectionItem());
    NOPEUI_CHECK(last_element->AccessibilityIsSelected());
    NOPEUI_CHECK(last_element->AccessibilitySelectionContainer() == view_element);
    last_element->RemoveFromAccessibilitySelection();
    NOPEUI_CHECK(view->SelectedIndex() == nopeui::kNoItemIndex);
    last_element->SelectAccessibility();
    NOPEUI_CHECK(view->SelectedIndex() == 999);
    NOPEUI_CHECK(view_element->HasAccessibilitySelection());
    std::vector<nopeui::Element*> selected;
    view_element->CollectAccessibilitySelection(selected);
    NOPEUI_CHECK(selected.size() == 1);
    NOPEUI_CHECK(selected[0] == last);

    // A row is one Tab stop for the whole list, not one per realized row.
    std::vector<nopeui::Element*> focusables;
    view_element->CollectFocusable(focusables);
    NOPEUI_CHECK(focusables.size() == 1);
    NOPEUI_CHECK(focusables[0] == view_element);

    view->SetRowCount(10);
    NOPEUI_CHECK(view->RowCount() == 10);
    NOPEUI_CHECK(view->SelectedIndex() == nopeui::kNoItemIndex);

    return 0;
}
