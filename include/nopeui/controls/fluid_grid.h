#ifndef NOPEUI_CONTROLS_FLUID_GRID_H_
#define NOPEUI_CONTROLS_FLUID_GRID_H_

#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// How a row spends the width the columns leave over.
enum class FluidJustify {
    // Cells fill their column; the row edges line up with the grid.
    Stretch,
    // Items keep their own width and pack from the leading edge.
    Start,
    Center,
    End,
    // Items keep their own width and the slack becomes extra gap.
    SpaceBetween,
};

// How an item sits in its row, which is as tall as the tallest item.
enum class FluidAlign {
    // Items fill the row height, so cards line up.
    Stretch,
    Top,
    Center,
    Bottom,
};

// Lays children out in as many equal columns as fit, the way
// repeat(auto-fill, minmax(min_item, 1fr)) does on the web. The column count
// follows the offered width, so the same tree reflows without breakpoints:
// wide windows show four cards, a split view shows two, a narrow pane one.
class FluidGrid : public Element {
public:
    static Ref<FluidGrid> Create() noexcept;

    void Add(Ref<Element> child) noexcept;
    // Removal and ordered insertion keep the layout and the parent links honest.
    bool RemoveChild(Element* child) noexcept override;
    void ClearChildren() noexcept override;
    bool InsertChild(std::size_t index, Ref<Element> child) noexcept override;
    void Clear() noexcept;

    // Floor for a column. A column is never narrower than this unless the
    // window itself is, which is when a single column takes over.
    void SetMinItemWidth(float width) noexcept;
    float MinItemWidth() const noexcept {
        return min_item_width_;
    }
    // A floor that grows with the grid's own width, the way a container query
    // would: small cards pack many columns on a small pane, and the cards get
    // roomier once the grid itself is wide. Below start_width the floor stays at
    // start_value, above end_width it stays at end_value.
    void SetFluidMinItemWidth(
        float start_width,
        float end_width,
        float start_value,
        float end_value) noexcept;
    void ClearFluidMinItemWidth() noexcept {
        fluid_min_ = false;
        InvalidateLayout();
    }
    bool HasFluidMinItemWidth() const noexcept {
        return fluid_min_;
    }
    // The floor in force at a given grid width.
    float MinItemWidthFor(float width) const noexcept;
    void SetColumnSpacing(float spacing) noexcept;
    float ColumnSpacing() const noexcept {
        return column_spacing_;
    }
    void SetRowSpacing(float spacing) noexcept;
    float RowSpacing() const noexcept {
        return row_spacing_;
    }
    // Optional ceiling on the column count; zero means as many as fit.
    void SetMaxColumns(int columns) noexcept;
    int MaxColumns() const noexcept {
        return max_columns_;
    }
    void SetJustify(FluidJustify justify) noexcept;
    FluidJustify Justify() const noexcept {
        return justify_;
    }
    void SetAlign(FluidAlign align) noexcept;
    FluidAlign Align() const noexcept {
        return align_;
    }
    // Where an item sits inside its column track when the row packs from the
    // leading edge (Justify Start or Stretch). Stretch keeps the packed run, so
    // the default layout is unchanged; Top reads as Stretch. Center and Bottom
    // switch the row to track placement, where every item starts on its column
    // line and the slack stays inside that column. Justify Center, End and
    // SpaceBetween move whole rows, so they keep their own placement.
    void SetColumnAlign(FluidAlign align) noexcept;
    FluidAlign ColumnAlign() const noexcept {
        return column_align_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"FluidGrid";
    }

    const std::vector<Ref<Element>>& Children() const noexcept {
        return children_;
    }

    // Column count for a width, exposed so tests and callers can reason about
    // the layout without measuring the tree.
    int ColumnsFor(float width) const noexcept;
    int ColumnCount() const noexcept {
        return columns_;
    }
    float RowHeight(int row) const noexcept;

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    Element* HitTestOverride(Point point) noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    void CollectChildren(std::vector<Element*>& elements) noexcept override;
    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(std::wstring_view name, const PropertyValue& value) noexcept override;

private:
    FluidGrid() noexcept = default;

    float CellWidth(float width, int columns) const noexcept;

    std::vector<Ref<Element>> children_;
    std::vector<float> row_heights_;
    float min_item_width_ = 240.0f;
    bool fluid_min_ = false;
    float fluid_start_width_ = 0.0f;
    float fluid_end_width_ = 0.0f;
    float fluid_start_value_ = 0.0f;
    float fluid_end_value_ = 0.0f;
    float column_spacing_ = 12.0f;
    float row_spacing_ = 12.0f;
    int max_columns_ = 0;
    int columns_ = 1;
    FluidJustify justify_ = FluidJustify::Stretch;
    FluidAlign align_ = FluidAlign::Stretch;
    FluidAlign column_align_ = FluidAlign::Stretch;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_FLUID_GRID_H_
