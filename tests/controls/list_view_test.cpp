// ListView always composes ScrollViewer with the external-scroll virtualizing
// panel, so a thousand rows keep a small realized set while selection scrolls.

#include "../test_check.h"

#include <algorithm>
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

    // The header is its own element above the rows, with one header item per
    // column, so the accessibility tree can reach the columns.
    auto* header = view->Header();
    NOPEUI_CHECK(header != nullptr);
    nopeui::Element* header_element = header;
    NOPEUI_CHECK(header_element->TypeName() == L"ListViewHeader");
    NOPEUI_CHECK(header_element->AccessibilityRole() == nopeui::AccessibleRole::Header);
    NOPEUI_CHECK(header->ColumnCount() == 3);
    NOPEUI_CHECK(header->Item(0)->Text() == L"Name");
    NOPEUI_CHECK(header->Item(1)->Text() == L"Status");
    NOPEUI_CHECK(header->Item(2)->Text() == L"Detail");
    for (std::size_t index = 0; index < 3; ++index) {
        auto* item = header->Item(index);
        nopeui::Element* item_element = item;
        NOPEUI_CHECK(item_element->AccessibilityRole() == nopeui::AccessibleRole::HeaderItem);
        NOPEUI_CHECK(item_element->AccessibilityName() == item->Text());
        NOPEUI_CHECK(item->Bounds().x == view->ColumnOffsets()[index]);
        NOPEUI_CHECK(item->Bounds().width == view->ColumnWidths()[index]);
    }
    NOPEUI_CHECK(view_element->HitTest(nopeui::Point{10.0f, 10.0f}) == header_element);
    NOPEUI_CHECK(view_element->HitTest(nopeui::Point{10.0f, 100.0f}) != header_element);

    std::vector<nopeui::Element*> children;
    view_element->CollectChildren(children);
    NOPEUI_CHECK(children.size() == 2);
    NOPEUI_CHECK(children[0] == header_element);
    std::vector<nopeui::Element*> header_children;
    header_element->CollectChildren(header_children);
    NOPEUI_CHECK(header_children.size() == 3);
    NOPEUI_CHECK(header_children[1] == header->Item(1));

    // A click on a header asks for a sort; a second click flips the direction.
    std::size_t sorted_column = nopeui::kNoItemIndex;
    bool sorted_ascending = false;
    view->SetOnSortRequested([&](std::size_t index, bool ascending) {
        sorted_column = index;
        sorted_ascending = ascending;
    });
    header_element->OnPointerDown(nopeui::Point{150.0f, 10.0f});
    header_element->OnPointerUp(nopeui::Point{150.0f, 10.0f});
    NOPEUI_CHECK(sorted_column == 1);
    NOPEUI_CHECK(sorted_ascending);
    NOPEUI_CHECK(view->SortColumn() == 1);
    NOPEUI_CHECK(view->SortAscending());
    NOPEUI_CHECK(header->Item(1)->IsSorted());
    NOPEUI_CHECK(!header->Item(0)->IsSorted());

    header_element->OnPointerDown(nopeui::Point{150.0f, 10.0f});
    header_element->OnPointerUp(nopeui::Point{150.0f, 10.0f});
    NOPEUI_CHECK(sorted_column == 1);
    NOPEUI_CHECK(!sorted_ascending);
    NOPEUI_CHECK(!view->SortAscending());

    // Dragging the separator after the first column pins that column to the
    // new width and re-splits the columns that still fill.
    NOPEUI_CHECK(header->SeparatorAt(120.0f) == 1);
    NOPEUI_CHECK(header->SeparatorAt(150.0f) == nopeui::kNoItemIndex);
    nopeui::Element* first_header_item = header->Item(0);
    nopeui::Element* second_header_item = header->Item(1);
    header_element->OnPointerDown(nopeui::Point{120.0f, 10.0f});
    header_element->OnPointerMove(nopeui::Point{160.0f, 10.0f});
    header_element->OnPointerUp(nopeui::Point{160.0f, 10.0f});
    NOPEUI_CHECK(view->Columns()[0].width == 160.0f);
    NOPEUI_CHECK(view->ColumnWidths()[0] == 160.0f);
    NOPEUI_CHECK(view->ColumnWidths()[1] == 180.0f);
    NOPEUI_CHECK(first_header_item->Bounds().width == 160.0f);
    NOPEUI_CHECK(second_header_item->Bounds().x == 160.0f);
    cell_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(cell_item != nullptr);
    NOPEUI_CHECK(cell_item->ColumnWidths()[0] == 160.0f);

    // Resizing the window re-splits the filling columns and reaches realized
    // rows.
    view->Measure(nopeui::Size{620.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 620.0f, 320.0f});
    NOPEUI_CHECK(view->ColumnWidths()[1] == 230.0f);
    cell_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(cell_item != nullptr);
    NOPEUI_CHECK(cell_item->ColumnWidths()[1] == 230.0f);

    // A drag cannot collapse a column below the minimum width.
    header_element->OnPointerDown(nopeui::Point{160.0f, 10.0f});
    header_element->OnPointerMove(nopeui::Point{0.0f, 10.0f});
    header_element->OnPointerUp(nopeui::Point{0.0f, 10.0f});
    NOPEUI_CHECK(view->ColumnWidths()[0] == 40.0f);

    // The pointer asks for the horizontal resize shape only over a separator,
    // and keeps it for the whole drag even after leaving the strip.
    const float separator = view->ColumnOffsets()[1];
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::Arrow);
    header_element->OnPointerMove(nopeui::Point{separator, 10.0f});
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::SizeHorizontal);
    header_element->OnPointerMove(nopeui::Point{separator + 80.0f, 10.0f});
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::Arrow);
    header_element->OnPointerLeave();
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::Arrow);
    header_element->OnPointerDown(nopeui::Point{separator, 10.0f});
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::SizeHorizontal);
    header_element->OnPointerUp(nopeui::Point{separator, 10.0f});
    NOPEUI_CHECK(header_element->Cursor() == nopeui::CursorType::Arrow);

    // Keyboard paging moves one page minus a row of context.
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    view->SetSelectedIndex(0);
    NOPEUI_CHECK(view_element->OnKeyDown(VK_NEXT));
    NOPEUI_CHECK(view->SelectedIndex() == 7);
    NOPEUI_CHECK(view_element->OnKeyDown(VK_PRIOR));
    NOPEUI_CHECK(view->SelectedIndex() == 0);

    // Columns wider than the viewport scroll horizontally; the header and the
    // realized rows share the offset and stay clipped to the viewport.
    view->SetColumns(std::vector<nopeui::ListViewColumn>{
        nopeui::ListViewColumn{L"A", 200.0f},
        nopeui::ListViewColumn{L"B", 200.0f},
        nopeui::ListViewColumn{L"C", 200.0f}});
    view->Measure(nopeui::Size{320.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 320.0f, 320.0f});
    NOPEUI_CHECK(view->ColumnWidths()[0] == 200.0f);
    NOPEUI_CHECK(view->ColumnOffsets()[2] == 400.0f);

    std::vector<nopeui::Element*> scrolled_children;
    view_element->CollectChildren(scrolled_children);
    NOPEUI_CHECK(scrolled_children.size() == 2);
    auto* scroller = dynamic_cast<nopeui::ScrollViewer*>(scrolled_children[1]);
    NOPEUI_CHECK(scroller != nullptr);
    scroller->SetHorizontalOffset(60.0f);
    NOPEUI_CHECK(scroller->HorizontalOffset() == 60.0f);
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 320.0f, 320.0f});
    NOPEUI_CHECK(header->Bounds().x == -60.0f);
    NOPEUI_CHECK(header->Item(0)->Bounds().x == -60.0f);
    auto* shifted_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(shifted_item != nullptr);
    NOPEUI_CHECK(shifted_item->Bounds().x == -60.0f);

    // Fitting a column to its content, first through the API and then through
    // a double click on the separator.
    scroller->SetHorizontalOffset(0.0f);
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 320.0f, 320.0f});
    NOPEUI_CHECK(view->Columns()[0].width == 200.0f);
    // The row limit bounds the measurement pass; zero measures every row.
    nopeui::ListViewRow wide_row;
    wide_row.cells = {L"Widest cell"};
    view->SetRow(1, wide_row);
    view->SetAutoFitRowLimit(1);
    view->AutoFitColumn(0);
    const float narrow_fit = view->Columns()[0].width;
    NOPEUI_CHECK(view->AutoFitRowLimit() == 1);
    view->SetAutoFitRowLimit(0);
    view->AutoFitColumn(0);
    NOPEUI_CHECK(view->Columns()[0].width > narrow_fit);
    const float fitted = view->Columns()[0].width;
    NOPEUI_CHECK(fitted < 200.0f);
    NOPEUI_CHECK(fitted >= 40.0f);

    const float edge = view->ColumnOffsets()[1];
    header_element->OnPointerDown(nopeui::Point{edge, 10.0f});
    header_element->OnPointerMove(nopeui::Point{edge + 60.0f, 10.0f});
    header_element->OnPointerUp(nopeui::Point{edge + 60.0f, 10.0f});
    NOPEUI_CHECK(view->Columns()[0].width > fitted);

    const float wide_edge = view->ColumnOffsets()[1];
    header_element->OnPointerDown(nopeui::Point{wide_edge, 10.0f});
    header_element->OnPointerUp(nopeui::Point{wide_edge, 10.0f});
    header_element->OnPointerDown(nopeui::Point{wide_edge, 10.0f});
    header_element->OnPointerUp(nopeui::Point{wide_edge, 10.0f});
    NOPEUI_CHECK(view->Columns()[0].width == fitted);

    // Dropping the columns returns the row to the title and detail pair.
    view->SetColumns({});
    NOPEUI_CHECK(view->HeaderHeight() == 0.0f);
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    auto* plain_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(plain_item != nullptr);
    NOPEUI_CHECK(plain_item->ColumnWidths().empty());
    NOPEUI_CHECK(plain_item->Bounds().y == 0.0f);

    // Rows carry a key so a sorted data set keeps its selection: the caller
    // reorders its own vector and hands it back, and the same row stays
    // selected at its new index.
    std::vector<nopeui::ListViewRow> keyed;
    for (std::size_t index = 0; index < 5; ++index) {
        nopeui::ListViewRow keyed_row;
        keyed_row.title = L"Key " + std::to_wstring(index);
        keyed_row.key = index * 10;
        keyed.push_back(std::move(keyed_row));
    }
    view->SetItems(keyed);
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    view->SetSelectedIndex(3);
    NOPEUI_CHECK(view->SelectedKey() == 30);

    std::reverse(keyed.begin(), keyed.end());
    changed = nopeui::kNoItemIndex;
    view->SetItems(keyed);
    NOPEUI_CHECK(view->SelectedIndex() == 1);
    NOPEUI_CHECK(view->SelectedKey() == 30);
    NOPEUI_CHECK(changed == 1);
    NOPEUI_CHECK(view->Row(1).title == L"Key 3");

    NOPEUI_CHECK(view->IndexOfKey(40) == 0);
    NOPEUI_CHECK(view->IndexOfKey(999) == nopeui::kNoItemIndex);
    // Replacing a row's key moves the index entry with it.
    view->SetRow(0, nopeui::ListViewRow{L"Key 40", L"", {}, 45});
    NOPEUI_CHECK(view->IndexOfKey(45) == 0);
    NOPEUI_CHECK(view->IndexOfKey(40) == nopeui::kNoItemIndex);
    view->SetSelectedKey(10);
    NOPEUI_CHECK(view->SelectedIndex() == 3);
    NOPEUI_CHECK(view->SelectedKey() == 10);

    // A refresh that drops the selected row clears the selection.
    std::vector<nopeui::ListViewRow> without;
    without.push_back(keyed[0]);
    without.push_back(keyed[1]);
    view->SetItems(without);
    NOPEUI_CHECK(view->SelectedIndex() == nopeui::kNoItemIndex);
    NOPEUI_CHECK(view->SelectedKey() == nopeui::kNoItemIndex);

    // Rows without keys keep the index-based behaviour.
    view->SetItems(MakeRows(6));
    view->SetSelectedIndex(2);
    view->SetItems(MakeRows(6));
    NOPEUI_CHECK(view->SelectedIndex() == 2);

    // SortBy orders by the column text, ignores case and keeps the selection
    // on the same row.
    view->SetColumns(std::vector<nopeui::ListViewColumn>{
        nopeui::ListViewColumn{L"Name", 0.0f}});
    std::vector<nopeui::ListViewRow> sortable;
    sortable.push_back(nopeui::ListViewRow{L"bravo", L"", {}, 1});
    sortable.push_back(nopeui::ListViewRow{L"Alpha", L"", {}, 2});
    sortable.push_back(nopeui::ListViewRow{L"charlie", L"", {}, 3});
    view->SetItems(sortable);
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    view->SetSelectedKey(2);
    NOPEUI_CHECK(view->SelectedIndex() == 1);

    view->SortBy(0, true);
    NOPEUI_CHECK(view->Row(0).title == L"Alpha");
    NOPEUI_CHECK(view->Row(1).title == L"bravo");
    NOPEUI_CHECK(view->Row(2).title == L"charlie");
    NOPEUI_CHECK(view->SelectedIndex() == 0);
    NOPEUI_CHECK(view->SelectedKey() == 2);
    NOPEUI_CHECK(view->SortColumn() == 0);
    NOPEUI_CHECK(view->SortAscending());
    NOPEUI_CHECK(view->Header()->Item(0)->IsSorted());
    // The sort happens in place, so the live containers must be rebound.
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    auto* sorted_item = static_cast<nopeui::ListViewItem*>(view->ContainerFor(0));
    NOPEUI_CHECK(sorted_item != nullptr);
    NOPEUI_CHECK(sorted_item->CellText(0) == L"Alpha");

    view->SortBy(0, false);
    NOPEUI_CHECK(view->Row(0).title == L"charlie");
    NOPEUI_CHECK(view->Row(2).title == L"Alpha");
    NOPEUI_CHECK(view->SelectedIndex() == 2);
    NOPEUI_CHECK(view->SelectedKey() == 2);
    NOPEUI_CHECK(!view->SortAscending());

    // Shrinking the row count clears a selection that no longer exists.
    view->SetItems(MakeRows(10));
    view->SetSelectedIndex(7);
    view->SetRowCount(4);
    NOPEUI_CHECK(view->RowCount() == 4);
    NOPEUI_CHECK(view->SelectedIndex() == nopeui::kNoItemIndex);

    // A header click sorts by itself; installing a handler takes over instead.
    view->SetOnSortRequested(nullptr);
    view->SetSort(nopeui::kNoItemIndex, true);
    std::vector<nopeui::ListViewRow> unsorted;
    unsorted.push_back(nopeui::ListViewRow{L"bravo", L"", {}, 1});
    unsorted.push_back(nopeui::ListViewRow{L"Alpha", L"", {}, 2});
    unsorted.push_back(nopeui::ListViewRow{L"charlie", L"", {}, 3});
    view->SetItems(unsorted);
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    view->SetSelectedKey(3);

    header_element->OnPointerDown(nopeui::Point{20.0f, 8.0f});
    header_element->OnPointerUp(nopeui::Point{20.0f, 8.0f});
    NOPEUI_CHECK(view->Row(0).title == L"Alpha");
    NOPEUI_CHECK(view->SortColumn() == 0);
    NOPEUI_CHECK(view->SortAscending());
    NOPEUI_CHECK(view->SelectedKey() == 3);
    NOPEUI_CHECK(view->SelectedIndex() == 2);

    header_element->OnPointerDown(nopeui::Point{20.0f, 8.0f});
    header_element->OnPointerUp(nopeui::Point{20.0f, 8.0f});
    NOPEUI_CHECK(view->Row(0).title == L"charlie");
    NOPEUI_CHECK(!view->SortAscending());

    std::size_t requested_column = nopeui::kNoItemIndex;
    bool requested_ascending = false;
    view->SetOnSortRequested([&](std::size_t index, bool ascending) {
        requested_column = index;
        requested_ascending = ascending;
    });
    const std::wstring order_before = view->Row(0).title;
    header_element->OnPointerDown(nopeui::Point{20.0f, 8.0f});
    header_element->OnPointerUp(nopeui::Point{20.0f, 8.0f});
    NOPEUI_CHECK(requested_column == 0);
    NOPEUI_CHECK(requested_ascending);
    NOPEUI_CHECK(view->Row(0).title == order_before);
    view->SetOnSortRequested(nullptr);

    // Multiple selection: a plain click replaces, a toggle flips one row and an
    // extend takes the range from the anchor.
    std::vector<nopeui::ListViewRow> multi;
    for (std::size_t index = 0; index < 6; ++index) {
        nopeui::ListViewRow entry;
        entry.title = L"Multi " + std::to_wstring(index);
        entry.key = 100 + index;
        multi.push_back(std::move(entry));
    }
    view->SetItems(multi);
    view->SetColumns(std::vector<nopeui::ListViewColumn>{
        nopeui::ListViewColumn{L"Name", 0.0f}});
    view->Measure(nopeui::Size{520.0f, 320.0f});
    view->Arrange(nopeui::Rect{0.0f, 0.0f, 520.0f, 320.0f});
    view->SetSelectionMode(nopeui::ListSelectionMode::Multiple);
    NOPEUI_CHECK(view_element->AccessibilityCanSelectMultiple());

    view->SelectItem(1, false, false);
    NOPEUI_CHECK(view->SelectedIndices().size() == 1);
    NOPEUI_CHECK(view->SelectedIndex() == 1);

    view->SelectItem(3, true, false);
    NOPEUI_CHECK(view->SelectedIndices().size() == 2);
    NOPEUI_CHECK(view->IsSelected(1));
    NOPEUI_CHECK(view->IsSelected(3));

    view->SelectItem(1, true, false);
    NOPEUI_CHECK(view->SelectedIndices().size() == 1);
    NOPEUI_CHECK(!view->IsSelected(1));

    // Extending starts from the anchor, so a second Shift click shrinks back to
    // the same row instead of growing from the previous end.
    view->SelectItem(1, false, false);
    view->SelectItem(4, false, true);
    NOPEUI_CHECK(view->SelectedIndices().size() == 4);
    NOPEUI_CHECK(view->SelectedIndex() == 4);
    view->SelectItem(2, false, true);
    NOPEUI_CHECK(view->SelectedIndices().size() == 2);
    NOPEUI_CHECK(view->IsSelected(1));
    NOPEUI_CHECK(view->IsSelected(2));

    // The realized rows and the accessibility contract follow the set.
    auto* multi_row = static_cast<nopeui::ListViewItem*>(view->ContainerFor(2));
    NOPEUI_CHECK(multi_row != nullptr);
    NOPEUI_CHECK(multi_row->IsSelected());
    std::vector<nopeui::Element*> multi_selected;
    view_element->CollectAccessibilitySelection(multi_selected);
    NOPEUI_CHECK(multi_selected.size() == 2);
    nopeui::Element* multi_row_element = multi_row;
    multi_row_element->RemoveFromAccessibilitySelection();
    NOPEUI_CHECK(view->SelectedIndices().size() == 1);
    multi_row_element->AddToAccessibilitySelection();
    NOPEUI_CHECK(view->SelectedIndices().size() == 2);

    // Space flips one row in multiple mode.
    NOPEUI_CHECK(view->OnItemKeyDown(5, VK_SPACE));
    NOPEUI_CHECK(view->IsSelected(5));
    NOPEUI_CHECK(view->SelectedIndices().size() == 3);

    // A data refresh keeps every selected row by key.
    std::reverse(multi.begin(), multi.end());
    view->SetItems(multi);
    NOPEUI_CHECK(view->SelectedIndices().size() == 3);
    NOPEUI_CHECK(view->IsSelected(view->IndexOfKey(101)));
    NOPEUI_CHECK(view->IsSelected(view->IndexOfKey(105)));

    // Switching back to single collapses the set to the primary row.
    view->SetSelectionMode(nopeui::ListSelectionMode::Single);
    NOPEUI_CHECK(!view_element->AccessibilityCanSelectMultiple());
    NOPEUI_CHECK(view->SelectedIndices().size() == 1);
    NOPEUI_CHECK(view->SelectedIndices()[0] == view->SelectedIndex());

    return 0;
}
