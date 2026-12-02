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
#include <iterator>

#include "nopeui/base/geometry.h"

namespace nopeui {

namespace {

constexpr float kUnbounded = 1.0e5f;

const PropertyMetadata kFluidGridProperties[] = {
    {L"MinItemWidth", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(240.0f)},
    {L"ColumnSpacing", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(12.0f)},
    {L"RowSpacing", PropertyValueType::Float, PropertyFlags::AffectsMeasure,
     PropertyValue(12.0f)},
    {L"MaxColumns", PropertyValueType::Int, PropertyFlags::AffectsMeasure,
     PropertyValue(0)},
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

int FluidGrid::ColumnsFor(float width) const noexcept {
    if (width >= kUnbounded || width <= 0.0f) {
        return 1;
    }
    // Every extra column costs a cell plus one gap, so the count is the number
    // of cells plus gaps that fit in the width.
    const float step = min_item_width_ + column_spacing_;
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
        for (int column = 0; column < columns_; ++column) {
            const std::size_t index =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_) +
                static_cast<std::size_t>(column);
            if (index >= children_.size()) {
                break;
            }
            const float x = bounds_.x + static_cast<float>(column) * (cell + column_spacing_);
            // Cells win over a child's own width and height, so cards share the
            // column evenly and rows line up on their tallest child.
            children_[index]->ArrangeWithSize(
                Rect{x, y, cell, row_height},
                Size{cell, row_height});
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

}  // namespace nopeui
