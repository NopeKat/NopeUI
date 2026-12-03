#include "nopeui/controls/fluid_grid.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/layout/fluid.h"

namespace nopeui {

namespace {

constexpr float kUnbounded = 1.0e5f;

std::wstring_view JustifyName(FluidJustify justify) noexcept {
    switch (justify) {
        case FluidJustify::Start:
            return L"Start";
        case FluidJustify::Center:
            return L"Center";
        case FluidJustify::End:
            return L"End";
        case FluidJustify::SpaceBetween:
            return L"SpaceBetween";
        case FluidJustify::Stretch:
            break;
    }
    return L"Stretch";
}

bool ParseJustify(std::wstring_view text, FluidJustify* justify) noexcept {
    if (text == L"Start") {
        *justify = FluidJustify::Start;
        return true;
    }
    if (text == L"Center") {
        *justify = FluidJustify::Center;
        return true;
    }
    if (text == L"End") {
        *justify = FluidJustify::End;
        return true;
    }
    if (text == L"SpaceBetween") {
        *justify = FluidJustify::SpaceBetween;
        return true;
    }
    if (text == L"Stretch") {
        *justify = FluidJustify::Stretch;
        return true;
    }
    return false;
}

std::wstring_view AlignName(FluidAlign align) noexcept {
    switch (align) {
        case FluidAlign::Top:
            return L"Top";
        case FluidAlign::Center:
            return L"Center";
        case FluidAlign::Bottom:
            return L"Bottom";
        case FluidAlign::Stretch:
            break;
    }
    return L"Stretch";
}

bool ParseAlign(std::wstring_view text, FluidAlign* align) noexcept {    if (text == L"Top") {
        *align = FluidAlign::Top;
        return true;
    }
    if (text == L"Center") {
        *align = FluidAlign::Center;
        return true;
    }
    if (text == L"Bottom") {
        *align = FluidAlign::Bottom;
        return true;
    }
    if (text == L"Stretch") {
        *align = FluidAlign::Stretch;
        return true;
    }
    return false;
}

// "start_width end_width start_value end_value", the four numbers the fluid
// floor needs, so the whole thing fits one markup attribute.
bool ParseFluidTuple(std::wstring_view text, float* values) noexcept {
    std::wstring buffer(text);
    wchar_t* cursor = buffer.data();
    for (int index = 0; index < 4; ++index) {
        wchar_t* end = nullptr;
        const double parsed = std::wcstod(cursor, &end);
        if (end == cursor) {
            return false;
        }
        values[index] = static_cast<float>(parsed);
        cursor = end;
    }
    return true;
}

std::wstring FormatFluidTuple(
    float start_width,
    float end_width,
    float start_value,
    float end_value) {
    wchar_t buffer[128] = {};
    std::swprintf(
        buffer,
        std::size(buffer),
        L"%g %g %g %g",
        static_cast<double>(start_width),
        static_cast<double>(end_width),
        static_cast<double>(start_value),
        static_cast<double>(end_value));
    return std::wstring(buffer);
}

const PropertyMetadata kFluidGridProperties[] = {
    {L"MinItemWidth", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(240.0f)},
    {L"ColumnSpacing", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(12.0f)},
    {L"RowSpacing", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(12.0f)},
    {L"MaxColumns", PropertyValueType::Int, PropertyFlags::AffectsMeasure,
     PropertyValue(0)},
    {L"Justify", PropertyValueType::String, PropertyFlags::AffectsArrange,
     PropertyValue(L"Stretch")},
    {L"Align", PropertyValueType::String, PropertyFlags::AffectsArrange,
     PropertyValue(L"Stretch")},
    {L"ColumnAlign", PropertyValueType::String, PropertyFlags::AffectsArrange,
     PropertyValue(L"Stretch")},
    {L"FluidMinItemWidth", PropertyValueType::String, PropertyFlags::AffectsMeasure,
     PropertyValue(L"")},
};

}  // namespace

Ref<FluidGrid> FluidGrid::Create() noexcept {
    return Ref<FluidGrid>(new FluidGrid());
}

void FluidGrid::Add(Ref<Element> child) noexcept {
    if (!child) {
        return;
    }
    child->SetParent(this);
    children_.push_back(std::move(child));
    InvalidateLayout();
}

void FluidGrid::Clear() noexcept {
    children_.clear();
    InvalidateLayout();
}

void FluidGrid::SetMinItemWidth(float width) noexcept {
    const float value = std::max(1.0f, width);
    if (min_item_width_ == value) {
        return;
    }
    min_item_width_ = value;
    InvalidateLayout();
}

void FluidGrid::SetColumnSpacing(float spacing) noexcept {
    const float value = std::max(0.0f, spacing);
    if (column_spacing_ == value) {
        return;
    }
    column_spacing_ = value;
    InvalidateLayout();
}

void FluidGrid::SetRowSpacing(float spacing) noexcept {
    const float value = std::max(0.0f, spacing);
    if (row_spacing_ == value) {
        return;
    }
    row_spacing_ = value;
    InvalidateLayout();
}

void FluidGrid::SetMaxColumns(int columns) noexcept {
    const int value = std::max(0, columns);
    if (max_columns_ == value) {
        return;
    }
    max_columns_ = value;
    InvalidateLayout();
}

void FluidGrid::SetFluidMinItemWidth(
    float start_width,
    float end_width,
    float start_value,
    float end_value) noexcept {
    // A reversed range would divide by zero, so an empty range is refused.
    if (end_width <= start_width || start_value <= 0.0f || end_value <= 0.0f) {
        return;
    }
    fluid_start_width_ = start_width;
    fluid_end_width_ = end_width;
    fluid_start_value_ = start_value;
    fluid_end_value_ = end_value;
    fluid_min_ = true;
    InvalidateLayout();
}

float FluidGrid::MinItemWidthFor(float width) const noexcept {
    if (!fluid_min_) {
        return min_item_width_;
    }
    return FluidValue(
        width,
        fluid_start_width_,
        fluid_end_width_,
        fluid_start_value_,
        fluid_end_value_);
}

void FluidGrid::SetAlign(FluidAlign align) noexcept {
    if (align_ == align) {
        return;
    }
    align_ = align;
    InvalidateLayout();
}

void FluidGrid::SetColumnAlign(FluidAlign align) noexcept {
    if (column_align_ == align) {
        return;
    }
    column_align_ = align;
    InvalidateLayout();
}

void FluidGrid::SetJustify(FluidJustify justify) noexcept {
    if (justify_ == justify) {
        return;
    }
    justify_ = justify;
    InvalidateLayout();
}

int FluidGrid::ColumnsFor(float width) const noexcept {    if (width >= kUnbounded || width <= 0.0f) {
        return 1;
    }
    // Every extra column costs a cell plus one gap, so the count is the number
    // of cells plus gaps that fit in the width.
    const float step = MinItemWidthFor(width) + column_spacing_;
    int columns = static_cast<int>(std::floor((width + column_spacing_) / step));
    columns = std::max(1, columns);
    if (max_columns_ > 0) {
        columns = std::min(columns, max_columns_);
    }
    return columns;
}

float FluidGrid::CellWidth(float width, int columns) const noexcept {
    if (columns <= 0) {
        return std::max(0.0f, width);
    }
    const float gaps = column_spacing_ * static_cast<float>(columns - 1);
    return std::max(0.0f, (width - gaps) / static_cast<float>(columns));
}

float FluidGrid::RowHeight(int row) const noexcept {
    if (row < 0 || static_cast<std::size_t>(row) >= row_heights_.size()) {
        return 0.0f;
    }
    return row_heights_[static_cast<std::size_t>(row)];
}

const PropertyMetadata* FluidGrid::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kFluidGridProperties);
    }
    return kFluidGridProperties;
}

bool FluidGrid::GetControlProperty(
    std::wstring_view name,
    PropertyValue* value) const noexcept {
    if (name == L"MinItemWidth") {
        *value = PropertyValue(min_item_width_);
        return true;
    }
    if (name == L"ColumnSpacing") {
        *value = PropertyValue(column_spacing_);
        return true;
    }
    if (name == L"RowSpacing") {
        *value = PropertyValue(row_spacing_);
        return true;
    }
    if (name == L"MaxColumns") {
        *value = PropertyValue(max_columns_);
        return true;
    }
    if (name == L"Justify") {
        *value = PropertyValue(std::wstring(JustifyName(justify_)));
        return true;
    }
    if (name == L"Align") {
        *value = PropertyValue(std::wstring(AlignName(align_)));
        return true;
    }
    if (name == L"ColumnAlign") {
        *value = PropertyValue(std::wstring(AlignName(column_align_)));
        return true;
    }
    if (name == L"FluidMinItemWidth") {
        *value = PropertyValue(fluid_min_
            ? FormatFluidTuple(
                  fluid_start_width_, fluid_end_width_, fluid_start_value_, fluid_end_value_)
            : std::wstring());
        return true;
    }
    return false;
}

bool FluidGrid::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    if (name == L"MinItemWidth") {
        float width = 0.0f;
        if (!value.AsFloat(&width)) {
            return false;
        }
        SetMinItemWidth(width);
        return true;
    }
    if (name == L"ColumnSpacing") {
        float spacing = 0.0f;
        if (!value.AsFloat(&spacing)) {
            return false;
        }
        SetColumnSpacing(spacing);
        return true;
    }
    if (name == L"RowSpacing") {
        float spacing = 0.0f;
        if (!value.AsFloat(&spacing)) {
            return false;
        }
        SetRowSpacing(spacing);
        return true;
    }
    if (name == L"MaxColumns") {
        int columns = 0;
        if (!value.AsInt(&columns)) {
            return false;
        }
        SetMaxColumns(columns);
        return true;
    }
    if (name == L"Justify") {
        std::wstring text;
        if (!value.AsString(&text)) {
            return false;
        }
        FluidJustify justify = FluidJustify::Stretch;
        if (!ParseJustify(text, &justify)) {
            return false;
        }
        SetJustify(justify);
        return true;
    }
    if (name == L"Align") {
        std::wstring text;
        if (!value.AsString(&text)) {
            return false;
        }
        FluidAlign align = FluidAlign::Stretch;
        if (!ParseAlign(text, &align)) {
            return false;
        }
        SetAlign(align);
        return true;
    }
    if (name == L"ColumnAlign") {
        std::wstring text;
        if (!value.AsString(&text)) {
            return false;
        }
        FluidAlign align = FluidAlign::Stretch;
        if (!ParseAlign(text, &align)) {
            return false;
        }
        SetColumnAlign(align);
        return true;
    }
    if (name == L"FluidMinItemWidth") {
        std::wstring text;
        if (!value.AsString(&text)) {
            return false;
        }
        // An empty string clears the fluid floor and goes back to the constant.
        if (text.empty()) {
            ClearFluidMinItemWidth();
            return true;
        }
        float numbers[4] = {};
        if (!ParseFluidTuple(text, numbers)) {
            return false;
        }
        SetFluidMinItemWidth(numbers[0], numbers[1], numbers[2], numbers[3]);
        return HasFluidMinItemWidth();
    }
    return false;
}

Size FluidGrid::MeasureOverride(Size available) noexcept {
    columns_ = ColumnsFor(available.width);
    row_heights_.clear();
    if (children_.empty()) {
        return Size{};
    }
    const float cell = CellWidth(available.width, columns_);
    const int rows =
        (static_cast<int>(children_.size()) + columns_ - 1) / columns_;
    row_heights_.assign(static_cast<std::size_t>(rows), 0.0f);
    for (std::size_t index = 0; index < children_.size(); ++index) {
        children_[index]->Measure(Size{cell, available.height});
        const int row = static_cast<int>(index) / columns_;
        row_heights_[static_cast<std::size_t>(row)] =
            std::max(row_heights_[static_cast<std::size_t>(row)],
                     children_[index]->DesiredSize().height);
    }
    float height = row_spacing_ * static_cast<float>(rows - 1);
    for (const float row_height : row_heights_) {
        height += row_height;
    }
    const float width = available.width >= kUnbounded
        ? cell * static_cast<float>(columns_) + column_spacing_ * static_cast<float>(columns_ - 1)
        : available.width;
    return Size{width, height};
}

Size FluidGrid::ArrangeOverride(Size final_size) noexcept {
    if (children_.empty()) {
        return final_size;
    }
    // The width can change between measure and arrange, so the column count is
    // worked out again here rather than reused from the measure pass.
    columns_ = ColumnsFor(final_size.width);
    const float cell = CellWidth(final_size.width, columns_);
    const int rows =
        (static_cast<int>(children_.size()) + columns_ - 1) / columns_;
    if (static_cast<int>(row_heights_.size()) != rows) {
        row_heights_.assign(static_cast<std::size_t>(rows), 0.0f);
    }
    for (std::size_t index = 0; index < children_.size(); ++index) {
        const int row = static_cast<int>(index) / columns_;
        row_heights_[static_cast<std::size_t>(row)] =
            std::max(row_heights_[static_cast<std::size_t>(row)],
                     children_[index]->DesiredSize().height);
    }
    float y = bounds_.y;
    for (int row = 0; row < rows; ++row) {
        const float row_height = row_heights_[static_cast<std::size_t>(row)];
        const int first = row * columns_;
        const int count = std::min(
            columns_, static_cast<int>(children_.size()) - first);
        // Cells win over a child's own width when the row stretches, so cards
        // share the column evenly; the other modes keep each item's width and
        // spend the slack between or beside them.
        std::vector<float> widths(static_cast<std::size_t>(count), cell);
        float used = 0.0f;
        for (int column = 0; column < count; ++column) {
            const float desired =
                children_[static_cast<std::size_t>(first + column)]->DesiredSize().width;
            float width = justify_ == FluidJustify::Stretch
                ? cell
                : std::min(desired, cell);
            widths[static_cast<std::size_t>(column)] = width;
            used += width;
        }
        const float gaps =
            column_spacing_ * static_cast<float>(count > 1 ? count - 1 : 0);
        float free = final_size.width - used - gaps;
        if (free < 0.0f) {
            free = 0.0f;
        }
        float x = bounds_.x;
        float gap = column_spacing_;
        switch (justify_) {
            case FluidJustify::Center:
                x += free * 0.5f;
                break;
            case FluidJustify::End:
                x += free;
                break;
            case FluidJustify::SpaceBetween:
                if (count > 1) {
                    gap += free / static_cast<float>(count - 1);
                }
                break;
            case FluidJustify::Start:
            case FluidJustify::Stretch:
                break;
        }
        // Column align opts into track placement; Stretch keeps the packed run
        // so the default layout is unchanged.
        const bool tracked =
            (justify_ == FluidJustify::Start || justify_ == FluidJustify::Stretch) &&
            column_align_ != FluidAlign::Stretch && column_align_ != FluidAlign::Top;
        for (int column = 0; column < count; ++column) {
            const float width = widths[static_cast<std::size_t>(column)];
            Element* child = children_[static_cast<std::size_t>(first + column)].Get();
            // Track mode keeps items on the column lines; the packed modes keep
            // the running x the justify pass produced.
            float cell_x = x;
            if (tracked) {
                float shift = 0.0f;
                if (column_align_ == FluidAlign::Center) {
                    shift = (cell - width) * 0.5f;
                } else if (column_align_ == FluidAlign::Bottom) {
                    shift = cell - width;
                }
                cell_x = bounds_.x + static_cast<float>(column) * (cell + column_spacing_) + shift;
            }
            // Stretch fills the row height; the others keep the item height and
            // sit against the row edge or its middle.
            float height = row_height;
            float offset = 0.0f;
            if (align_ != FluidAlign::Stretch) {
                height = std::min(child->DesiredSize().height, row_height);
                if (align_ == FluidAlign::Center) {
                    offset = (row_height - height) * 0.5f;
                } else if (align_ == FluidAlign::Bottom) {
                    offset = row_height - height;
                }
            }
            child->ArrangeWithSize(
                Rect{cell_x, y + offset, width, height},
                Size{width, height});
            x += width + gap;
        }
        y += row_height + row_spacing_;
    }
    return final_size;
}

void FluidGrid::PaintContent(ID2D1RenderTarget* target) noexcept {
    PushContentClip(target);
    for (const auto& child : children_) {
        child->Paint(target);
    }
    PopContentClip(target);
}

Element* FluidGrid::HitTestOverride(Point point) noexcept {
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Element* hit = (*it)->HitTest(point);
        if (hit != nullptr) {
            return hit;
        }
    }
    return nullptr;
}

void FluidGrid::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (!IsEnabled() || !IsVisible()) {
        return;
    }
    for (const auto& child : children_) {
        child->CollectFocusable(elements);
    }
}

void FluidGrid::CollectChildren(std::vector<Element*>& elements) noexcept {
    if (!IsVisible()) {
        return;
    }
    for (const auto& child : children_) {
        elements.push_back(child.Get());
    }
}


bool FluidGrid::RemoveChild(Element* child) noexcept {
    if (child == nullptr) {
        return false;
    }
    for (auto it = children_.begin(); it != children_.end(); ++it) {
        if (it->Get() == child) {
            children_.erase(it);
            child->SetParent(nullptr);
            InvalidateLayout();
            return true;
        }
    }
    return false;
}

void FluidGrid::ClearChildren() noexcept {
    if (children_.empty()) {
        return;
    }
    for (auto& child : children_) {
        child->SetParent(nullptr);
    }
    children_.clear();
    InvalidateLayout();
}

bool FluidGrid::InsertChild(std::size_t index, Ref<Element> child) noexcept {
    if (!child || index > children_.size()) {
        return false;
    }
    child->SetParent(this);
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index),
                     std::move(child));
    InvalidateLayout();
    return true;
}}  // namespace nopeui
