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

    // Columns: a pinned name column plus two columns that share the rest.
    NOPEUI_CHECK(view->HeaderHeight() == 0.0f);
    view->SetColumns(std::vector<nopeui::ListViewColumn>{
        nopeui::ListViewColumn{L"Name", 120.0f},
        nopeui::ListViewColumn{L"Status", 0.0f},
        nopeui::ListViewColumn{L"Detail", 0.0f}});
    NOPEUI_CHECK(view->ColumnCount() == 3);
    NOPEUI_CHECK(view->HeaderHeight() == 32.0f);

    const std::vector<float> widths = view->ResolveColumnWidths(520.0f);
    NOPEUI_CHECK(widths.size() == 3);
    NOPEUI_CHECK(widths[0] == 120.0f);
    NOPEUI_CHECK(widths[1] == 200.0f);
    NOPEUI_CHECK(widths[2] == 200.0f);
    const std::vector<float> offsets = view->ResolveColumnOffsets(520.0f);
    NOPEUI_CHECK(offsets.size() == 3);
    NOPEUI_CHECK(offsets[0] == 0.0f);
    NOPEUI_CHECK(offsets[1] == 120.0f);
    NOPEUI_CHECK(offsets[2] == 320.0f);

    // A fixed layout never grows and always keeps its widths.
    const std::vector<float> fixed = view->ResolveColumnWidths(60.0f);
    NOPEUI_CHECK(fixed[0] == 120.0f);
    NOPEUI_CHECK(fixed[1] == 0.0f);

    // Rows carry one string per column; the title and detail stay the
    // fallback for the first two cells.
    view->SetRowCount(40);
    nopeui::ListViewRow cells_row;
    cells_row.title = L"Ignored";
    cells_row.cells = {L"Alpha", L"Ready", L"First row"};
    view->SetRow(0, cells_row);
    view->SetSelectedIndex(0);

    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    NOPEUI_CHECK(view->ColumnWidths().size() == 3);
    NOPEUI_CHECK(view->ColumnWidths()[1] == 200.0f);

    auto* cell_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(cell_item != nullptr);
    NOPEUI_CHECK(cell_item->CellText(0) == L"Alpha");
    NOPEUI_CHECK(cell_item->CellText(1) == L"Ready");
    NOPEUI_CHECK(cell_item->CellText(2) == L"First row");
    NOPEUI_CHECK(cell_item->ColumnWidths().size() == 3);
    NOPEUI_CHECK(cell_item->ColumnWidths()[2] == 200.0f);
    NOPEUI_CHECK(static_cast<nopeui::Element*>(cell_item)->AccessibilityName() == L"Alpha");

    // The header pushes the scrolling content down by its own height.
    NOPEUI_CHECK(cell_item->Bounds().y == 32.0f);
    NOPEUI_CHECK(static_cast<nopeui::Element*>(view->ContainerFor(1))->Bounds().y == 68.0f);

    // A click on the header belongs to the list, not to a row.
    NOPEUI_CHECK(view_element->HitTest(nopeui::Point{10.0f, 10.0f}) == view_element);
    NOPEUI_CHECK(view_element->HitTest(nopeui::Point{10.0f, 100.0f}) != view_element);

    // Resizing re-splits the filling columns and reaches realized rows.
    view->Measure(nopeui::Size{620.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 620.0f, 320.0f});
    NOPEUI_CHECK(view->ColumnWidths()[1] == 250.0f);
    cell_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(cell_item != nullptr);
    NOPEUI_CHECK(cell_item->ColumnWidths()[1] == 250.0f);

    // Dropping the columns returns the row to the title and detail pair.
    view->SetColumns({});
    NOPEUI_CHECK(view->HeaderHeight() == 0.0f);
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    auto* plain_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(plain_item != nullptr);
    NOPEUI_CHECK(plain_item->ColumnWidths().empty());
    NOPEUI_CHECK(plain_item->Bounds().y == 0.0f);

    view->SetSelectedIndex(30);
    view->SetRowCount(10);
    NOPEUI_CHECK(view->RowCount() == 10);
    NOPEUI_CHECK(view->SelectedIndex() == nopeui::kNoItemIndex);

    return 0;
}
