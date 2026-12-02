#ifndef NOPEUI_CONTROLS_LIST_VIEW_H_
#define NOPEUI_CONTROLS_LIST_VIEW_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/controls/list_view_header.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/virtualizing_panel.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

class ListView;

// One column of a list. A width of zero or less means the column takes an
// equal share of whatever the fixed columns leave over, so a row can mix a
// pinned name column with filling detail columns.
struct ListViewColumn {
    std::wstring header;
    float width = 0.0f;
};

// Single keeps exactly one row selected; Multiple lets a click with Ctrl flip a
// row and a click with Shift take the range from the anchor.
enum class ListSelectionMode {
    Single,
    Multiple,
};

// One data row: a primary title on the left and a secondary detail on the
// right. When the view has columns, `cells` supplies one string per column and
// the title and detail are used only as the fallback for the first two cells.
// The row element is recycled by the same container generator the list box
// uses.
struct ListViewRow {
    std::wstring title;
    std::wstring detail;
    std::vector<std::wstring> cells;
    // Identity of the row across data refreshes. When it is left at
    // kNoItemIndex the view falls back to the index, so a plain list does not
    // need keys, while a list that sorts or filters keeps its selection on the
    // same row.
    std::size_t key = kNoItemIndex;

    std::wstring_view CellText(std::size_t index) const noexcept {
        if (index < cells.size()) {
            return cells[index];
        }
        if (index == 0) {
            return title;
        }
        if (index == 1) {
            return detail;
        }
        return {};
    }
};

class ListViewItem : public Element {
public:
    static Ref<ListViewItem> Create() noexcept;

    void SetRow(const ListViewRow& row) noexcept;
    // Column widths and their left edges, in item-local coordinates. An empty
    // list means the row paints as a single title and detail pair.
    void SetColumnLayout(
        const std::vector<float>& widths,
        const std::vector<float>& offsets) noexcept;
    const std::vector<float>& ColumnWidths() const noexcept {
        return column_widths_;
    }
    std::wstring_view CellText(std::size_t index) const noexcept {
        return row_.CellText(index);
    }
    void SetOwner(ListView* owner, std::size_t index) noexcept;
    void SetSelected(bool selected) noexcept;
    bool IsSelected() const noexcept {
        return selected_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ListViewItem";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool IsFocusable() const noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnKeyUp(unsigned int key) noexcept override;

    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    bool HasAccessibilitySelectionItem() const noexcept override;
    bool AccessibilityIsSelected() const noexcept override;
    void SelectAccessibility() noexcept override;
    void AddToAccessibilitySelection() noexcept override;
    void RemoveFromAccessibilitySelection() noexcept override;
    Element* AccessibilitySelectionContainer() noexcept override;

private:
    ListViewItem() noexcept = default;

    void RebuildRuns() noexcept;

    ListViewRow row_;
    std::unique_ptr<graphics::TextRun> title_run_;
    std::unique_ptr<graphics::TextRun> detail_run_;
    std::vector<std::unique_ptr<graphics::TextRun>> cell_runs_;
    std::vector<float> column_widths_;
    std::vector<float> column_offsets_;
    ListView* owner_ = nullptr;
    std::size_t index_ = 0;
    bool selected_ = false;
    bool hovered_ = false;
    bool pressed_ = false;
};

// A virtualized selection list that always scrolls through a ScrollViewer. The
// list box keeps its own scroll mode; this one is the composition the later
// grouped and templated views will extend.
class ListView : public Element {
public:
    static Ref<ListView> Create() noexcept;

    void SetRows(std::vector<ListViewRow> rows) noexcept;
    // Replaces the data. Selection follows the row key, so a caller that sorts
    // or filters its own rows and hands them back keeps the same row selected
    // and is told the new index.
    void SetItems(std::vector<ListViewRow> items) noexcept;
    void SetRowCount(std::size_t count) noexcept;
    std::size_t RowCount() const noexcept {
        return rows_.size();
    }
    void SetRow(std::size_t index, ListViewRow row) noexcept;
    const ListViewRow& Row(std::size_t index) const noexcept;
    std::size_t IndexOfKey(std::size_t key) const noexcept;

    void SetRowHeight(float height) noexcept;
    float RowHeight() const noexcept {
        return row_height_;
    }

    // Columns turn the row into a header plus one cell per column. Without
    // columns the view keeps the single title and detail pair.
    void SetColumns(std::vector<ListViewColumn> columns) noexcept;
    const std::vector<ListViewColumn>& Columns() const noexcept {
        return columns_;
    }
    std::size_t ColumnCount() const noexcept {
        return columns_.size();
    }
    // Resolved widths for a content width: fixed columns keep their width and
    // the rest share what is left.
    std::vector<float> ResolveColumnWidths(float content_width) const noexcept;
    // Left edge of every column, the same length as ResolveColumnWidths.
    std::vector<float> ResolveColumnOffsets(float content_width) const noexcept;
    const std::vector<float>& ColumnWidths() const noexcept {
        return column_widths_;
    }
    const std::vector<float>& ColumnOffsets() const noexcept {
        return column_offsets_;
    }
    float HeaderHeight() const noexcept {
        return columns_.empty() ? 0.0f : header_height_;
    }
    void SetHeaderHeight(float height) noexcept;
    // Fits a column to its header and the early rows, the same as a double
    // click on the separator to the left of it.
    void AutoFitColumn(std::size_t column) noexcept;
    // Rows AutoFitColumn measures. Zero measures every row; the default is
    // 2000, which keeps a double click off the UI thread on a long list.
    void SetAutoFitRowLimit(std::size_t rows) noexcept {
        auto_fit_row_limit_ = rows;
    }
    std::size_t AutoFitRowLimit() const noexcept {
        return auto_fit_row_limit_;
    }
    ListViewHeader* Header() const noexcept {
        return header_ ? header_.Get() : nullptr;
    }

    // Sorted column and direction, drawn as a marker under the header label.
    // The view does not reorder its rows; it reports the request and leaves the
    // ordering to the caller.
    void SetSort(std::size_t column, bool ascending) noexcept;
    std::size_t SortColumn() const noexcept {
        return sort_column_;
    }
    bool SortAscending() const noexcept {
        return sort_ascending_;
    }
    void SetOnSortRequested(std::function<void(std::size_t, bool)> handler) {
        sort_requested_ = std::move(handler);
    }
    // Orders the rows by the text of one column and leaves the selection on the
    // same row. The comparison ignores case, so a caller that only wants the
    // usual column sort does not need its own comparator.
    void SortBy(std::size_t column, bool ascending) noexcept;

    void SetSelectedIndex(std::size_t index) noexcept;
    std::size_t SelectedIndex() const noexcept {
        return selected_;
    }
    // Key of the selected row, or kNoItemIndex when nothing is selected or the
    // row has no key.
    std::size_t SelectedKey() const noexcept;
    void SetSelectedKey(std::size_t key) noexcept;
    void ClearSelection() noexcept;

    void SetSelectionMode(ListSelectionMode mode) noexcept;
    ListSelectionMode SelectionMode() const noexcept {
        return selection_mode_;
    }
    bool IsSelected(std::size_t index) const noexcept;
    // Every selected row, ascending. In single mode it holds at most one entry
    // and agrees with SelectedIndex.
    const std::vector<std::size_t>& SelectedIndices() const noexcept {
        return selection_;
    }
    // Applies one click: a plain click replaces the selection, a toggle flips a
    // single row, and an extend takes the range from the anchor. Single mode
    // treats all three as a plain click.
    void SelectItem(std::size_t index, bool toggle, bool extend) noexcept;
    void ToggleSelectedIndex(std::size_t index) noexcept;
    void ExtendSelectionTo(std::size_t index) noexcept;
    void AddToSelection(std::size_t index) noexcept;
    void RemoveFromSelection(std::size_t index) noexcept;
    void SetOnSelectionChanged(std::function<void(std::size_t)> handler) {
        selection_changed_ = std::move(handler);
    }

    void ScrollRowIntoView(std::size_t index) noexcept;
    Element* ContainerFor(std::size_t index) const noexcept;

    bool OnItemKeyDown(std::size_t index, unsigned int key) noexcept;
    bool OnItemKeyUp(std::size_t index, unsigned int key) noexcept;

    std::wstring_view TypeName() const noexcept override {
        return L"ListView";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    Element* HitTestOverride(Point point) noexcept override;
    void CollectChildren(std::vector<Element*>& elements) noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    bool IsFocusable() const noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnKeyUp(unsigned int key) noexcept override;

    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    bool HasAccessibilitySelection() const noexcept override;
    bool AccessibilityCanSelectMultiple() const noexcept override;
    bool AccessibilityIsSelectionRequired() const noexcept override;
    void CollectAccessibilitySelection(std::vector<Element*>& elements) noexcept override;

private:
    ListView() noexcept = default;

    void Initialize() noexcept;
    void EnsureHeader() noexcept;
    void ArrangeHeader() noexcept;
    void MoveSelectionBy(int delta, bool extend) noexcept;
    void SelectAll() noexcept;
    int PageStep() const noexcept;
    void ApplySelection(std::vector<std::size_t> indices, std::size_t focus) noexcept;
    void UpdateRealizedSelection() noexcept;
    void SyncRealizedColumns() noexcept;
    void UpdateColumnLayout(float content_width) noexcept;
    void RebuildKeyIndex() noexcept;
    void UpdateKeyIndex(std::size_t index, std::size_t previous_key) noexcept;
    void NotifySelection() noexcept;

    Ref<ScrollViewer> scroll_;
    Ref<VirtualizingPanel> panel_;
    Ref<ListViewHeader> header_;
    std::vector<ListViewRow> rows_;
    // Key to row index, so a selection can follow keys without a scan per row.
    std::unordered_map<std::size_t, std::size_t> key_index_;
    std::vector<ListViewColumn> columns_;
    std::vector<float> column_widths_;
    std::vector<float> column_offsets_;
    float content_width_ = 0.0f;
    std::function<void(std::size_t)> selection_changed_;
    std::function<void(std::size_t, bool)> sort_requested_;
    std::vector<std::size_t> selection_;
    std::size_t selected_ = kNoItemIndex;
    std::size_t anchor_ = kNoItemIndex;
    std::size_t sort_column_ = kNoItemIndex;
    float row_height_ = 36.0f;
    float header_height_ = 32.0f;
    std::size_t auto_fit_row_limit_ = 2000;
    bool sort_ascending_ = true;
    ListSelectionMode selection_mode_ = ListSelectionMode::Single;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_LIST_VIEW_H_
