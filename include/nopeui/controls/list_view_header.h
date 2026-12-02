#ifndef NOPEUI_CONTROLS_LIST_VIEW_HEADER_H_
#define NOPEUI_CONTROLS_LIST_VIEW_HEADER_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/controls/virtualizing_panel.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Horizontal inset shared by a column header and the cells under it, so a
// header label lines up with its column.
inline constexpr float kListViewColumnPadding = 12.0f;

class ListViewHeader;

// One column header. The parent header owns the column geometry; the item only
// draws its label and the sort marker.
class ListViewHeaderItem : public Element {
public:
    static Ref<ListViewHeaderItem> Create() noexcept;

    void SetText(std::wstring text) noexcept;
    std::wstring_view Text() const noexcept {
        return text_;
    }
    void SetSorted(bool sorted, bool ascending) noexcept;
    bool IsSorted() const noexcept {
        return sorted_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ListViewHeaderItem";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;

    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;

private:
    ListViewHeaderItem() noexcept = default;

    std::wstring text_;
    std::unique_ptr<graphics::TextRun> run_;
    bool sorted_ = false;
    bool ascending_ = true;
};

// Column header strip: a row of header items over the columns of a ListView.
// Dragging a separator between two headers resizes the column on its left and
// a click on a header asks for a sort, so the strip owns the pointer handling
// that a plain painted header could not.
class ListViewHeader : public Element {
public:
    static Ref<ListViewHeader> Create() noexcept;

    void SetColumns(std::vector<std::wstring> headers) noexcept;
    std::size_t ColumnCount() const noexcept {
        return items_.size();
    }
    ListViewHeaderItem* Item(std::size_t index) const noexcept;

    // Column geometry, kept in sync with the list so a header lines up with the
    // cells below it.
    void SetColumnLayout(
        const std::vector<float>& widths,
        const std::vector<float>& offsets) noexcept;
    const std::vector<float>& ColumnWidths() const noexcept {
        return widths_;
    }
    const std::vector<float>& ColumnOffsets() const noexcept {
        return offsets_;
    }

    void SetSort(std::size_t column, bool ascending) noexcept;
    std::size_t SortColumn() const noexcept {
        return sort_column_;
    }
    bool SortAscending() const noexcept {
        return sorted_ascending_;
    }

    void SetResizable(bool resizable) noexcept {
        resizable_ = resizable;
    }
    bool Resizable() const noexcept {
        return resizable_;
    }

    void SetOnColumnClicked(std::function<void(std::size_t)> handler) {
        clicked_ = std::move(handler);
    }
    void SetOnColumnResized(std::function<void(std::size_t, float)> handler) {
        resized_ = std::move(handler);
    }
    // A second press on the same separator within the double-click time asks
    // the list to fit that column to its content.
    void SetOnColumnAutoFit(std::function<void(std::size_t)> handler) {
        auto_fit_ = std::move(handler);
    }

    // Column separator under a header-local x, or kNoItemIndex.
    std::size_t SeparatorAt(float x) const noexcept;
    std::size_t ColumnAt(float x) const noexcept;

    std::wstring_view TypeName() const noexcept override {
        return L"ListViewHeader";
    }

    // A separator under the pointer, or an active resize drag, asks for the
    // horizontal resize pointer.
    CursorType Cursor() const noexcept override;

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    Element* HitTestOverride(Point point) noexcept override;
    void CollectChildren(std::vector<Element*>& elements) noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerMove(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    void OnPointerLeave() noexcept override;

    AccessibleRole AccessibilityRole() const noexcept override;

private:
    ListViewHeader() noexcept = default;

    void UpdateSortMarks() noexcept;

    std::vector<Ref<ListViewHeaderItem>> items_;
    std::vector<float> widths_;
    std::vector<float> offsets_;
    std::function<void(std::size_t)> clicked_;
    std::function<void(std::size_t, float)> resized_;
    std::function<void(std::size_t)> auto_fit_;
    std::size_t sort_column_ = kNoItemIndex;
    std::size_t pressed_column_ = kNoItemIndex;
    std::size_t resize_column_ = kNoItemIndex;
    std::size_t hot_separator_ = kNoItemIndex;
    float resize_start_x_ = 0.0f;
    float resize_start_width_ = 0.0f;
    std::size_t auto_fit_column_ = kNoItemIndex;
    unsigned long auto_fit_time_ = 0;
    float auto_fit_x_ = 0.0f;
    bool sorted_ascending_ = true;
    bool resizable_ = true;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_LIST_VIEW_HEADER_H_
