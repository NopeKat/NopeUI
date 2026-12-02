#include "nopeui/controls/list_view_header.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {
// How close a pointer must be to a column edge before it grabs the separator.
constexpr float kSeparatorGrab = 4.0f;
// A drag cannot make a column narrower than this.
constexpr float kMinResizeWidth = 40.0f;
// Two presses on a separator within this distance count as a double click.
constexpr float kDoubleClickSlop = 4.0f;
constexpr float kSortMarkHeight = 2.0f;
}  // namespace

Ref<ListViewHeaderItem> ListViewHeaderItem::Create() noexcept {
    return Ref<ListViewHeaderItem>(new ListViewHeaderItem());
}

void ListViewHeaderItem::SetText(std::wstring text) noexcept {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    run_.reset();
    if (!text_.empty()) {
        graphics::TextStyle style;
        style.size = 12.0f;
        style.bold = true;
        style.ellipsis = true;
        auto created = graphics::TextRun::Create(text_, style);
        if (created.ok()) {
            run_ = std::move(created.value());
        }
    }
    Invalidate();
}

void ListViewHeaderItem::SetSorted(bool sorted, bool ascending) noexcept {
    if (sorted_ == sorted && ascending_ == ascending) {
        return;
    }
    sorted_ = sorted;
    ascending_ = ascending;
    Invalidate();
}

Size ListViewHeaderItem::MeasureOverride(Size available) noexcept {
    return Size{available.width, available.height};
}

void ListViewHeaderItem::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const bool enabled = IsEnabled();
    if (run_ != nullptr) {
        const Size size = run_->Measure();
        run_->Draw(
            target,
            Point{
                bounds_.x + kListViewColumnPadding,
                bounds_.y + (bounds_.height - size.height) / 2.0f},
            enabled ? (sorted_ ? colors.text : colors.text_secondary)
                    : colors.text_disabled);
    }
    if (sorted_ && enabled) {
        // The sort marker is a short accent bar under the label: it reads at a
        // glance without a glyph whose direction would be easy to misread at
        // this size.
        ComPtr<ID2D1SolidColorBrush> brush;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent),
                brush.GetAddressOf()))) {
            const float left = bounds_.x + kListViewColumnPadding;
            const float right = (std::max)(left, bounds_.Right() - kListViewColumnPadding);
            const float bottom = bounds_.Bottom() - 2.0f;
            target->FillRectangle(
                D2D1::RectF(left, bottom - kSortMarkHeight, right, bottom),
                brush.Get());
        }
    }
}

AccessibleRole ListViewHeaderItem::AccessibilityRole() const noexcept {
    return AccessibleRole::HeaderItem;
}

std::wstring ListViewHeaderItem::AccessibilityName() const {
    return text_;
}

Ref<ListViewHeader> ListViewHeader::Create() noexcept {
    return Ref<ListViewHeader>(new ListViewHeader());
}

void ListViewHeader::SetColumns(std::vector<std::wstring> headers) noexcept {
    if (items_.size() < headers.size()) {
        items_.reserve(headers.size());
        while (items_.size() < headers.size()) {
            Ref<ListViewHeaderItem> item = ListViewHeaderItem::Create();
            item->SetParent(this);
            items_.push_back(std::move(item));
        }
    }
    while (items_.size() > headers.size()) {
        items_.pop_back();
    }
    for (std::size_t index = 0; index < headers.size(); ++index) {
        items_[index]->SetText(std::move(headers[index]));
    }
    if (sort_column_ >= items_.size()) {
        sort_column_ = kNoItemIndex;
    }
    UpdateSortMarks();
    InvalidateLayout();
}

ListViewHeaderItem* ListViewHeader::Item(std::size_t index) const noexcept {
    return index < items_.size() ? items_[index].Get() : nullptr;
}

void ListViewHeader::SetColumnLayout(
    const std::vector<float>& widths,
    const std::vector<float>& offsets) noexcept {
    if (widths_ == widths && offsets_ == offsets) {
        return;
    }
    widths_ = widths;
    offsets_ = offsets;
    InvalidateLayout();
}

void ListViewHeader::SetSort(std::size_t column, bool ascending) noexcept {
    sort_column_ = column < items_.size() ? column : kNoItemIndex;
    sorted_ascending_ = ascending;
    UpdateSortMarks();
}

void ListViewHeader::UpdateSortMarks() noexcept {
    for (std::size_t index = 0; index < items_.size(); ++index) {
        items_[index]->SetSorted(
            index == sort_column_,
            index == sort_column_ ? sorted_ascending_ : true);
    }
}

std::size_t ListViewHeader::SeparatorAt(float x) const noexcept {
    if (!resizable_ || widths_.size() < 2) {
        return kNoItemIndex;
    }
    for (std::size_t index = 1; index < offsets_.size(); ++index) {
        if (std::fabs(x - offsets_[index]) <= kSeparatorGrab) {
            return index;
        }
    }
    return kNoItemIndex;
}

std::size_t ListViewHeader::ColumnAt(float x) const noexcept {
    for (std::size_t index = 0; index < widths_.size(); ++index) {
        if (x >= offsets_[index] && x < offsets_[index] + widths_[index]) {
            return index;
        }
    }
    return kNoItemIndex;
}

Size ListViewHeader::MeasureOverride(Size available) noexcept {
    for (Ref<ListViewHeaderItem>& item : items_) {
        item->Measure(Size{available.width, available.height});
    }
    return available;
}

Size ListViewHeader::ArrangeOverride(Size final_size) noexcept {
    for (std::size_t index = 0; index < items_.size(); ++index) {
        if (index >= widths_.size() || index >= offsets_.size()) {
            items_[index]->Arrange(Rect{});
            continue;
        }
        items_[index]->Arrange(Rect{
            bounds_.x + offsets_[index],
            bounds_.y,
            widths_[index],
            final_size.height});
    }
    return final_size;
}

void ListViewHeader::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.surface),
            brush.GetAddressOf()))) {
        target->FillRectangle(
            D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
            brush.Get());
        brush->SetColor(D2D1::ColorF(colors.surface_border));
        const float bottom = bounds_.Bottom();
        target->FillRectangle(
            D2D1::RectF(bounds_.x, bottom - 1.0f, bounds_.Right(), bottom),
            brush.Get());
        for (std::size_t index = 1; index < offsets_.size(); ++index) {
            const float x = bounds_.x + offsets_[index];
            target->FillRectangle(
                D2D1::RectF(x, bounds_.y, x + 1.0f, bottom - 1.0f),
                brush.Get());
        }
        if (hot_separator_ != kNoItemIndex && hot_separator_ < offsets_.size()) {
            brush->SetColor(D2D1::ColorF(colors.accent, 0.6f));
            const float x = bounds_.x + offsets_[hot_separator_];
            target->FillRectangle(
                D2D1::RectF(x - 1.0f, bounds_.y, x + 2.0f, bottom - 1.0f),
                brush.Get());
        }
    }
    for (Ref<ListViewHeaderItem>& item : items_) {
        item->Paint(target);
    }
}

Element* ListViewHeader::HitTestOverride(Point point) noexcept {
    // The strip handles its own pointer input so a separator drag keeps working
    // while the pointer crosses from one header into the next.
    return Contains(point) ? this : nullptr;
}

void ListViewHeader::CollectChildren(std::vector<Element*>& elements) noexcept {
    for (Ref<ListViewHeaderItem>& item : items_) {
        elements.push_back(item.Get());
    }
}

void ListViewHeader::CollectFocusable(std::vector<Element*>&) noexcept {}

void ListViewHeader::OnPointerDown(Point point) noexcept {
    if (!IsEnabled()) {
        return;
    }
    const std::size_t separator = SeparatorAt(point.x - bounds_.x);
    if (separator != kNoItemIndex) {
        const std::size_t column = separator - 1;
        const unsigned long now = ::GetTickCount();
        if (column == auto_fit_column_ &&
            now - auto_fit_time_ <= ::GetDoubleClickTime() &&
            std::fabs(point.x - auto_fit_x_) <= kDoubleClickSlop) {
            // The second press of a double click fits the column instead of
            // starting another resize drag.
            auto_fit_column_ = kNoItemIndex;
            hot_separator_ = separator;
            if (auto_fit_) {
                auto_fit_(column);
            }
            return;
        }
        auto_fit_column_ = column;
        auto_fit_time_ = now;
        auto_fit_x_ = point.x;
        resize_column_ = column;
        resize_start_x_ = point.x;
        resize_start_width_ = resize_column_ < widths_.size()
            ? widths_[resize_column_]
            : 0.0f;
        return;
    }
    // Any press away from a separator breaks the pair.
    auto_fit_column_ = kNoItemIndex;
    pressed_column_ = ColumnAt(point.x - bounds_.x);
}

void ListViewHeader::OnPointerMove(Point point) noexcept {
    if (resize_column_ != kNoItemIndex) {
        if (resize_column_ >= widths_.size() || !resized_) {
            return;
        }
        // A real drag is not the first half of a double click.
        if (std::fabs(point.x - resize_start_x_) > kDoubleClickSlop) {
            auto_fit_column_ = kNoItemIndex;
        }
        const float width = (std::max)(
            kMinResizeWidth,
            resize_start_width_ + (point.x - resize_start_x_));
        if (width != widths_[resize_column_]) {
            resized_(resize_column_, width);
        }
        return;
    }
    const std::size_t separator = SeparatorAt(point.x - bounds_.x);
    if (separator != hot_separator_) {
        hot_separator_ = separator;
        Invalidate();
    }
}

void ListViewHeader::OnPointerUp(Point point) noexcept {
    const bool was_resizing = resize_column_ != kNoItemIndex;
    resize_column_ = kNoItemIndex;
    if (was_resizing) {
        return;
    }
    const std::size_t column = pressed_column_;
    pressed_column_ = kNoItemIndex;
    if (column != kNoItemIndex &&
        ColumnAt(point.x - bounds_.x) == column &&
        clicked_) {
        clicked_(column);
    }
}

void ListViewHeader::OnPointerLeave() noexcept {
    if (hot_separator_ != kNoItemIndex) {
        hot_separator_ = kNoItemIndex;
        Invalidate();
    }
}

AccessibleRole ListViewHeader::AccessibilityRole() const noexcept {
    return AccessibleRole::Header;
}

CursorType ListViewHeader::Cursor() const noexcept {
    if (resize_column_ != kNoItemIndex || hot_separator_ != kNoItemIndex) {
        return CursorType::SizeHorizontal;
    }
    return CursorType::Arrow;
}

}  // namespace nopeui
