#include "nopeui/controls/list_view.h"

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
#include <cwctype>
#include <utility>

#include "nopeui/controls/control_state.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {
constexpr float kPaddingX = kListViewColumnPadding;
constexpr float kUnboundedHeight = 100000.0f;
// Auto-fit stops after this many rows, so a very long list sizes to its early
// content instead of blocking the UI thread on a full text measurement pass.
constexpr std::size_t kAutoFitRowLimit = 2000;

// Case-insensitive comparison used by SortBy: cell text is user data, so
// "Alpha" sorts before "bravo" instead of after it.
int CompareCellText(std::wstring_view left, std::wstring_view right) noexcept {
    const std::size_t count = (std::min)(left.size(), right.size());
    for (std::size_t index = 0; index < count; ++index) {
        const wchar_t left_char =
            static_cast<wchar_t>(std::towlower(left[index]));
        const wchar_t right_char =
            static_cast<wchar_t>(std::towlower(right[index]));
        if (left_char != right_char) {
            return left_char < right_char ? -1 : 1;
        }
    }
    if (left.size() == right.size()) {
        return 0;
    }
    return left.size() < right.size() ? -1 : 1;
}
}  // namespace

Ref<ListViewItem> ListViewItem::Create() noexcept {
    return Ref<ListViewItem>(new ListViewItem());
}

void ListViewItem::SetRow(const ListViewRow& row) noexcept {
    row_ = row;
    RebuildRuns();
    InvalidateLayout();
}

void ListViewItem::SetColumnLayout(
    const std::vector<float>& widths,
    const std::vector<float>& offsets) noexcept {
    if (column_widths_ == widths && column_offsets_ == offsets) {
        return;
    }
    column_widths_ = widths;
    column_offsets_ = offsets;
    RebuildRuns();
    Invalidate();
}

void ListViewItem::RebuildRuns() noexcept {
    title_run_.reset();
    detail_run_.reset();
    cell_runs_.clear();
    cell_runs_.resize(column_widths_.size());
    if (!column_widths_.empty()) {
        // Columned rows draw one trimmed run per column, so a narrow column
        // ends in an ellipsis instead of spilling into its neighbor.
        for (std::size_t index = 0; index < column_widths_.size(); ++index) {
            const std::wstring_view text = row_.CellText(index);
            const float limit = column_widths_[index] - 2.0f * kPaddingX;
            if (text.empty() || limit < 8.0f) {
                continue;
            }
            graphics::TextStyle style;
            style.size = index == 0 ? 14.0f : 13.0f;
            style.ellipsis = true;
            auto created = graphics::TextRun::Create(text, style, limit);
            if (created.ok()) {
                cell_runs_[index] = std::move(created.value());
            }
        }
        return;
    }
    if (!row_.title.empty()) {
        auto created = graphics::TextRun::Create(row_.title, graphics::TextStyle{});
        if (created.ok()) {
            title_run_ = std::move(created.value());
        }
    }
    if (!row_.detail.empty()) {
        graphics::TextStyle detail_style;
        detail_style.size = 12.0f;
        detail_style.ellipsis = true;
        auto created = graphics::TextRun::Create(row_.detail, detail_style);
        if (created.ok()) {
            detail_run_ = std::move(created.value());
        }
    }
}

void ListViewItem::SetOwner(ListView* owner, std::size_t index) noexcept {
    owner_ = owner;
    index_ = index;
}

void ListViewItem::SetSelected(bool selected) noexcept {
    if (selected_ == selected) {
        return;
    }
    selected_ = selected;
    Invalidate();
}

Size ListViewItem::MeasureOverride(Size available) noexcept {
    return Size{available.width, (std::min)(36.0f, available.height)};
}

void ListViewItem::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();
    const ControlState state = ResolveControlState(IsEnabled(), hovered_, pressed_);
    std::uint32_t background = 0;
    if (selected_) {
        background = colors.accent;
    } else if (state == ControlState::Pressed) {
        background = colors.button_pressed;
    } else if (state == ControlState::Hovered) {
        background = colors.button_hover;
    }
    if (background != 0) {
        ComPtr<ID2D1SolidColorBrush> brush;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(background, selected_ ? 0.32f : 1.0f),
                brush.GetAddressOf()))) {
            target->FillRectangle(
                D2D1::RectF(
                    bounds_.x,
                    bounds_.y,
                    bounds_.Right(),
                    bounds_.Bottom()),
                brush.Get());
        }
    }

    const std::uint32_t title_color = IsEnabled()
        ? ForegroundOr(colors.text)
        : colors.text_disabled;
    const std::uint32_t cell_color = IsEnabled()
        ? colors.text_secondary
        : colors.text_disabled;
    if (!column_widths_.empty()) {
        ComPtr<ID2D1SolidColorBrush> separator;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.surface_border, 0.7f),
                separator.GetAddressOf()))) {
            for (std::size_t index = 1; index < column_offsets_.size(); ++index) {
                const float x = bounds_.x + column_offsets_[index];
                target->FillRectangle(
                    D2D1::RectF(x, bounds_.y, x + 1.0f, bounds_.Bottom()),
                    separator.Get());
            }
        }
        for (std::size_t index = 0; index < cell_runs_.size(); ++index) {
            if (index >= column_offsets_.size() || cell_runs_[index] == nullptr) {
                continue;
            }
            const Size size = cell_runs_[index]->Measure();
            cell_runs_[index]->Draw(
                target,
                Point{
                    bounds_.x + column_offsets_[index] + kPaddingX,
                    bounds_.y + (bounds_.height - size.height) / 2.0f},
                index == 0 ? title_color : cell_color);
        }
    } else {
        if (title_run_ != nullptr) {
            const Size title = title_run_->Measure();
            title_run_->Draw(
                target,
                Point{
                    bounds_.x + kPaddingX,
                    bounds_.y + (bounds_.height - title.height) / 2.0f},
                title_color);
        }
        if (detail_run_ != nullptr) {
            const Size detail = detail_run_->Measure();
            const float x = bounds_.Right() - kPaddingX - detail.width;
            detail_run_->Draw(
                target,
                Point{x, bounds_.y + (bounds_.height - detail.height) / 2.0f},
                colors.text_secondary);
        }
    }

    if (IsFocused() && IsEnabled()) {
        ComPtr<ID2D1SolidColorBrush> focus;
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent), focus.GetAddressOf()))) {
            target->DrawRectangle(
                D2D1::RectF(
                    bounds_.x + 1.0f,
                    bounds_.y + 1.0f,
                    bounds_.Right() - 1.0f,
                    bounds_.Bottom() - 1.0f),
                focus.Get(),
                1.0f);
        }
    }
}

void ListViewItem::OnPointerEnter() noexcept {
    hovered_ = true;
    Invalidate();
}

void ListViewItem::OnPointerLeave() noexcept {
    hovered_ = false;
    pressed_ = false;
    Invalidate();
}

void ListViewItem::OnPointerDown(Point point) noexcept {
    if (Contains(point)) {
        pressed_ = true;
        Invalidate();
    }
}

void ListViewItem::OnPointerUp(Point point) noexcept {
    const bool activate = pressed_ && Contains(point);
    pressed_ = false;
    Invalidate();
    if (activate && owner_ != nullptr) {
        // The pointer events do not carry modifiers, so read them here: Ctrl
        // flips one row and Shift takes the range from the anchor.
        const bool toggle = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool extend = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        owner_->SelectItem(index_, toggle, extend);
    }
}

bool ListViewItem::IsFocusable() const noexcept {
    return IsEnabled();
}

void ListViewItem::CollectFocusable(std::vector<Element*>&) noexcept {}

bool ListViewItem::OnKeyDown(unsigned int key) noexcept {
    return owner_ != nullptr && owner_->OnItemKeyDown(index_, key);
}

bool ListViewItem::OnKeyUp(unsigned int key) noexcept {
    return owner_ != nullptr && owner_->OnItemKeyUp(index_, key);
}

AccessibleRole ListViewItem::AccessibilityRole() const noexcept {
    return AccessibleRole::ListItem;
}

std::wstring ListViewItem::AccessibilityName() const {
    return std::wstring(row_.CellText(0));
}

bool ListViewItem::HasAccessibilitySelectionItem() const noexcept {
    return true;
}

bool ListViewItem::AccessibilityIsSelected() const noexcept {
    return selected_;
}

void ListViewItem::SelectAccessibility() noexcept {
    if (owner_ != nullptr) {
        owner_->SetSelectedIndex(index_);
    }
}

void ListViewItem::AddToAccessibilitySelection() noexcept {
    if (owner_ != nullptr) {
        owner_->AddToSelection(index_);
    }
}

void ListViewItem::RemoveFromAccessibilitySelection() noexcept {
    if (owner_ != nullptr) {
        owner_->RemoveFromSelection(index_);
    }
}

Element* ListViewItem::AccessibilitySelectionContainer() noexcept {
    return owner_;
}

Ref<ListView> ListView::Create() noexcept {
    Ref<ListView> view(new ListView());
    view->Initialize();
    return view;
}

void ListView::Initialize() noexcept {
    panel_ = VirtualizingPanel::Create();
    panel_->SetItemHeight(row_height_);
    panel_->SetExternalScroll(true);
    panel_->Generator().Configure(
        [] { return ListViewItem::Create(); },
        [this](Element* element, std::size_t index) {
            auto* item = static_cast<ListViewItem*>(element);
            item->SetOwner(this, index);
            item->SetRow(index < rows_.size() ? rows_[index] : ListViewRow{});
            item->SetColumnLayout(column_widths_, column_offsets_);
            item->SetSelected(IsSelected(index));
        });
    panel_->SetOnSelectionChanged([this](std::size_t index) {
        // The panel is told the focus row from ApplySelection, so an echo of
        // the value already in force must not collapse a multiple selection.
        if (index == selected_) {
            return;
        }
        SetSelectedIndex(index);
    });

    scroll_ = ScrollViewer::Create();
    scroll_->SetChild(panel_);
    scroll_->SetParent(this);
    SetAccessibilityName(L"List");
}

void ListView::SetRows(std::vector<ListViewRow> rows) noexcept {
    SetItems(std::move(rows));
}

void ListView::SetItems(std::vector<ListViewRow> items) noexcept {
    // Keys carry the selection across a reorder, so a caller that sorts or
    // filters its own data keeps every selected row that is still present.
    std::vector<std::size_t> previous_keys;
    previous_keys.reserve(selection_.size());
    for (std::size_t index : selection_) {
        if (index < rows_.size()) {
            previous_keys.push_back(rows_[index].key);
        }
    }
    const std::size_t previous_anchor_key =
        selected_ < rows_.size() ? rows_[selected_].key : kNoItemIndex;
    const std::size_t previous_anchor = selected_;

    rows_ = std::move(items);
    RebuildKeyIndex();
    std::vector<std::size_t> next;
    std::size_t next_focus = kNoItemIndex;
    if (previous_anchor_key != kNoItemIndex) {
        for (std::size_t key : previous_keys) {
            const std::size_t index = IndexOfKey(key);
            if (index != kNoItemIndex) {
                next.push_back(index);
            }
        }
        next_focus = IndexOfKey(previous_anchor_key);
    } else if (previous_anchor < rows_.size()) {
        next.push_back(previous_anchor);
        next_focus = previous_anchor;
    }
    panel_->SetItemCount(rows_.size());
    ApplySelection(std::move(next), next_focus);
    InvalidateLayout();
}

std::size_t ListView::IndexOfKey(std::size_t key) const noexcept {
    if (key == kNoItemIndex) {
        return kNoItemIndex;
    }
    const auto found = key_index_.find(key);
    return found == key_index_.end() ? kNoItemIndex : found->second;
}

void ListView::RebuildKeyIndex() noexcept {
    key_index_.clear();
    key_index_.reserve(rows_.size());
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        const std::size_t key = rows_[index].key;
        if (key != kNoItemIndex) {
            // The first row with a key wins, which is what the linear scan the
            // index replaces used to return.
            key_index_.emplace(key, index);
        }
    }
}

void ListView::UpdateKeyIndex(
    std::size_t index,
    std::size_t previous_key) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    const std::size_t key = rows_[index].key;
    if (key == previous_key) {
        return;
    }
    if (previous_key != kNoItemIndex) {
        const auto found = key_index_.find(previous_key);
        if (found != key_index_.end() && found->second == index) {
            key_index_.erase(found);
            // A duplicate key further down the list takes the slot back, so
            // the lookup keeps returning the first row that still has it.
            for (std::size_t other = 0; other < rows_.size(); ++other) {
                if (other != index && rows_[other].key == previous_key) {
                    key_index_.emplace(previous_key, other);
                    break;
                }
            }
        }
    }
    if (key != kNoItemIndex) {
        key_index_.emplace(key, index);
    }
}

std::size_t ListView::SelectedKey() const noexcept {
    return selected_ < rows_.size() ? rows_[selected_].key : kNoItemIndex;
}

void ListView::SetSelectedKey(std::size_t key) noexcept {
    const std::size_t index = IndexOfKey(key);
    if (index != kNoItemIndex) {
        SetSelectedIndex(index);
    }
}

void ListView::SetRowCount(std::size_t count) noexcept {
    if (rows_.size() == count) {
        return;
    }
    rows_.resize(count);
    RebuildKeyIndex();
    panel_->SetItemCount(count);
    // Rows that no longer exist drop out of the selection.
    ApplySelection(selection_, selected_);
    InvalidateLayout();
}

bool ListView::IsSelected(std::size_t index) const noexcept {
    return std::binary_search(selection_.begin(), selection_.end(), index);
}

void ListView::ApplySelection(
    std::vector<std::size_t> indices,
    std::size_t focus) noexcept {
    indices.erase(
        std::remove_if(
            indices.begin(),
            indices.end(),
            [this](std::size_t index) { return index >= rows_.size(); }),
        indices.end());
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    const bool changed = indices != selection_;
    selection_ = std::move(indices);

    if (selection_.empty()) {
        selected_ = kNoItemIndex;
        anchor_ = kNoItemIndex;
    } else {
        if (focus != kNoItemIndex && IsSelected(focus)) {
            selected_ = focus;
        } else {
            selected_ = selection_.back();
        }
        if (anchor_ == kNoItemIndex || !IsSelected(anchor_)) {
            anchor_ = selected_;
        }
    }
    panel_->SetSelectedIndex(selected_);
    UpdateRealizedSelection();
    if (changed) {
        if (selected_ != kNoItemIndex) {
            ScrollRowIntoView(selected_);
        }
        NotifySelection();
    }
    Invalidate();
}

void ListView::SetSelectionMode(ListSelectionMode mode) noexcept {
    if (selection_mode_ == mode) {
        return;
    }
    selection_mode_ = mode;
    if (mode == ListSelectionMode::Single && selection_.size() > 1) {
        ApplySelection({selected_}, selected_);
    }
}

void ListView::SelectItem(
    std::size_t index,
    bool toggle,
    bool extend) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    if (selection_mode_ == ListSelectionMode::Single) {
        SetSelectedIndex(index);
        return;
    }
    if (toggle) {
        ToggleSelectedIndex(index);
        return;
    }
    if (extend) {
        ExtendSelectionTo(index);
        return;
    }
    SetSelectedIndex(index);
}

void ListView::ToggleSelectedIndex(std::size_t index) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    if (selection_mode_ == ListSelectionMode::Single) {
        SetSelectedIndex(index);
        return;
    }
    std::vector<std::size_t> next = selection_;
    const auto found = std::find(next.begin(), next.end(), index);
    if (found != next.end()) {
        next.erase(found);
    } else {
        next.push_back(index);
    }
    anchor_ = index;
    ApplySelection(std::move(next), index);
}

void ListView::ExtendSelectionTo(std::size_t index) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    if (selection_mode_ == ListSelectionMode::Single) {
        SetSelectedIndex(index);
        return;
    }
    const std::size_t from = anchor_ != kNoItemIndex ? anchor_ : index;
    const std::size_t first = (std::min)(from, index);
    const std::size_t last = (std::max)(from, index);
    std::vector<std::size_t> next;
    next.reserve(last - first + 1);
    for (std::size_t row = first; row <= last; ++row) {
        next.push_back(row);
    }
    // The anchor stays where the range started, so a second Shift click grows
    // from the same row instead of from the previous end.
    ApplySelection(std::move(next), index);
}

void ListView::AddToSelection(std::size_t index) noexcept {
    if (index >= rows_.size() || selection_mode_ == ListSelectionMode::Single) {
        SetSelectedIndex(index);
        return;
    }
    std::vector<std::size_t> next = selection_;
    next.push_back(index);
    ApplySelection(std::move(next), index);
}

void ListView::RemoveFromSelection(std::size_t index) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    if (selection_mode_ == ListSelectionMode::Single) {
        if (selected_ == index) {
            ClearSelection();
        }
        return;
    }
    std::vector<std::size_t> next = selection_;
    const auto found = std::find(next.begin(), next.end(), index);
    if (found == next.end()) {
        return;
    }
    next.erase(found);
    ApplySelection(std::move(next), kNoItemIndex);
}

void ListView::SetRow(std::size_t index, ListViewRow row) noexcept {
    if (index >= rows_.size()) {
        return;
    }
    const std::size_t previous_key = rows_[index].key;
    rows_[index] = std::move(row);
    UpdateKeyIndex(index, previous_key);
    Element* container = panel_->ContainerFor(index);
    if (container != nullptr) {
        static_cast<ListViewItem*>(container)->SetRow(rows_[index]);
    }
}

const ListViewRow& ListView::Row(std::size_t index) const noexcept {
    static const ListViewRow empty;
    return index < rows_.size() ? rows_[index] : empty;
}

void ListView::SetRowHeight(float height) noexcept {
    const float next = height > 1.0f ? height : 1.0f;
    if (row_height_ == next) {
        return;
    }
    row_height_ = next;
    panel_->SetItemHeight(next);
    InvalidateLayout();
}

void ListView::EnsureHeader() noexcept {
    if (header_) {
        return;
    }
    header_ = ListViewHeader::Create();
    header_->SetParent(this);
    header_->SetOnColumnClicked([this](std::size_t index) {
        if (index >= columns_.size()) {
            return;
        }
        const bool ascending = index == sort_column_ ? !sort_ascending_ : true;
        if (sort_requested_) {
            // A handler takes over the ordering, which is the way to use a
            // custom comparison or an external data source.
            SetSort(index, ascending);
            sort_requested_(index, ascending);
            return;
        }
        SortBy(index, ascending);
    });
    header_->SetOnColumnResized([this](std::size_t index, float width) {
        if (index >= columns_.size()) {
            return;
        }
        // Resizing pins the column: it stops sharing the leftover space with
        // the other filling columns until it is given a width of zero again.
        columns_[index].width = width;
        UpdateColumnLayout(bounds_.width);
        ArrangeHeader();
        SyncRealizedColumns();
        Invalidate();
    });
    header_->SetOnColumnAutoFit([this](std::size_t index) {
        AutoFitColumn(index);
    });
}

void ListView::ArrangeHeader() noexcept {
    if (!header_ || columns_.empty()) {
        return;
    }
    header_->SetColumnLayout(column_widths_, column_offsets_);
    // The header follows the rows' horizontal offset but stays above the
    // scrolling content; painting is clipped to the viewport.
    const float offset = scroll_ ? scroll_->HorizontalOffset() : 0.0f;
    header_->Arrange(Rect{
        bounds_.x - offset,
        bounds_.y,
        (std::max)(bounds_.width, content_width_),
        header_height_});
}

void ListView::SetColumns(std::vector<ListViewColumn> columns) noexcept {
    columns_ = std::move(columns);
    column_widths_.clear();
    column_offsets_.clear();
    if (columns_.empty()) {
        UpdateColumnLayout(bounds_.width);
        SyncRealizedColumns();
        InvalidateLayout();
        return;
    }
    EnsureHeader();
    std::vector<std::wstring> headers;
    headers.reserve(columns_.size());
    for (const ListViewColumn& column : columns_) {
        headers.push_back(column.header);
    }
    header_->SetColumns(std::move(headers));
    header_->SetSort(sort_column_, sort_ascending_);
    UpdateColumnLayout(bounds_.width);
    SyncRealizedColumns();
    InvalidateLayout();
}

void ListView::SetSort(std::size_t column, bool ascending) noexcept {
    sort_column_ = column < columns_.size() ? column : kNoItemIndex;
    sort_ascending_ = ascending;
    if (header_) {
        header_->SetSort(sort_column_, sort_ascending_);
    }
    Invalidate();
}

void ListView::SortBy(std::size_t column, bool ascending) noexcept {
    if (!rows_.empty()) {
        // The rows are sorted in place, so the selection is captured by key
        // first and mapped back afterwards instead of copying the whole table.
        std::vector<std::size_t> previous_keys;
        previous_keys.reserve(selection_.size());
        for (std::size_t index : selection_) {
            previous_keys.push_back(
                index < rows_.size() ? rows_[index].key : kNoItemIndex);
        }
        const std::size_t focus_key =
            selected_ < rows_.size() ? rows_[selected_].key : kNoItemIndex;

        std::stable_sort(
            rows_.begin(),
            rows_.end(),
            [column, ascending](
                const ListViewRow& left,
                const ListViewRow& right) {
                const int order =
                    CompareCellText(left.CellText(column), right.CellText(column));
                return ascending ? order < 0 : order > 0;
            });
        RebuildKeyIndex();
        // Live containers still point at the old order.
        panel_->RefreshItems();

        SetSort(column, ascending);
        if (focus_key == kNoItemIndex) {
            // Rows without keys have no identity to follow, so the selection
            // keeps the index it had, which is the fallback SetItems uses.
            std::vector<std::size_t> next;
            if (selected_ < rows_.size()) {
                next.push_back(selected_);
            }
            ApplySelection(std::move(next), selected_);
        } else {
            std::vector<std::size_t> next;
            next.reserve(previous_keys.size());
            for (std::size_t key : previous_keys) {
                const std::size_t index = IndexOfKey(key);
                if (index != kNoItemIndex) {
                    next.push_back(index);
                }
            }
            ApplySelection(std::move(next), IndexOfKey(focus_key));
        }
        InvalidateLayout();
        return;
    }
    SetSort(column, ascending);
}

void ListView::SetHeaderHeight(float height) noexcept {
    const float next = height > 1.0f ? height : 1.0f;
    if (header_height_ == next) {
        return;
    }
    header_height_ = next;
    InvalidateLayout();
}

void ListView::AutoFitColumn(std::size_t column) noexcept {
    if (column >= columns_.size()) {
        return;
    }
    graphics::TextStyle style;
    style.size = column == 0 ? 14.0f : 13.0f;
    float widest = 0.0f;
    const auto consider = [&widest, &style](std::wstring_view text) {
        if (text.empty()) {
            return;
        }
        auto run = graphics::TextRun::Create(text, style);
        if (run.ok()) {
            widest = (std::max)(widest, run.value()->Measure().width);
        }
    };
    consider(columns_[column].header);
    const std::size_t limit = (std::min)(rows_.size(), kAutoFitRowLimit);
    for (std::size_t index = 0; index < limit; ++index) {
        consider(rows_[index].CellText(column));
    }
    if (widest <= 0.0f) {
        return;
    }
    // The padding matches the cells, and the extra pixel keeps the separator
    // off the widest glyph.
    columns_[column].width = (std::max)(40.0f, widest + 2.0f * kPaddingX + 2.0f);
    UpdateColumnLayout(bounds_.width);
    ArrangeHeader();
    SyncRealizedColumns();
    Invalidate();
}

std::vector<float> ListView::ResolveColumnWidths(float content_width) const noexcept {
    std::vector<float> widths;
    if (columns_.empty()) {
        return widths;
    }
    widths.assign(columns_.size(), 0.0f);
    float fixed_total = 0.0f;
    std::size_t fill_count = 0;
    for (std::size_t index = 0; index < columns_.size(); ++index) {
        if (columns_[index].width > 0.0f) {
            widths[index] = columns_[index].width;
            fixed_total += columns_[index].width;
        } else {
            ++fill_count;
        }
    }
    if (fill_count == 0) {
        return widths;
    }
    const float remaining = (std::max)(0.0f, content_width - fixed_total);
    const float each = remaining / static_cast<float>(fill_count);
    for (std::size_t index = 0; index < widths.size(); ++index) {
        if (columns_[index].width <= 0.0f) {
            widths[index] = each;
        }
    }
    return widths;
}

std::vector<float> ListView::ResolveColumnOffsets(float content_width) const noexcept {
    const std::vector<float> widths = ResolveColumnWidths(content_width);
    std::vector<float> offsets(widths.size(), 0.0f);
    float cursor = 0.0f;
    for (std::size_t index = 0; index < widths.size(); ++index) {
        offsets[index] = cursor;
        cursor += widths[index];
    }
    return offsets;
}

void ListView::UpdateColumnLayout(float content_width) noexcept {
    std::vector<float> widths = ResolveColumnWidths(content_width);
    std::vector<float> offsets;
    offsets.reserve(widths.size());
    float cursor = 0.0f;
    for (std::size_t index = 0; index < widths.size(); ++index) {
        offsets.push_back(cursor);
        cursor += widths[index];
    }
    // The rows want the full column run; when it is wider than the viewport
    // the host's horizontal scrollbar takes over.
    content_width_ = cursor;
    if (panel_) {
        panel_->SetContentWidth(content_width_);
    }
    if (widths == column_widths_ && offsets == column_offsets_) {
        return;
    }
    column_widths_ = std::move(widths);
    column_offsets_ = std::move(offsets);
    if (header_) {
        header_->SetColumnLayout(column_widths_, column_offsets_);
    }
}

void ListView::SyncRealizedColumns() noexcept {
    const auto range = panel_->VisibleRange();
    if (range.first == kNoItemIndex) {
        return;
    }
    for (std::size_t index = range.first;
         index <= range.second && index < rows_.size();
         ++index) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            static_cast<ListViewItem*>(container)
                ->SetColumnLayout(column_widths_, column_offsets_);
        }
    }
}

void ListView::SetSelectedIndex(std::size_t index) noexcept {
    if (index >= rows_.size()) {
        index = kNoItemIndex;
    }
    anchor_ = index;
    ApplySelection(
        index == kNoItemIndex
            ? std::vector<std::size_t>{}
            : std::vector<std::size_t>{index},
        index);
}

void ListView::ClearSelection() noexcept {
    anchor_ = kNoItemIndex;
    ApplySelection({}, kNoItemIndex);
}

void ListView::ScrollRowIntoView(std::size_t index) noexcept {
    if (index >= rows_.size() || !scroll_) {
        return;
    }
    const float top = static_cast<float>(index) * row_height_;
    const float bottom = top + row_height_;
    const float viewport = scroll_->Bounds().height;
    float offset = scroll_->VerticalOffset();
    if (top < offset) {
        offset = top;
    } else if (bottom > offset + viewport) {
        offset = bottom - viewport;
    }
    scroll_->SetVerticalOffset(offset);
}

Element* ListView::ContainerFor(std::size_t index) const noexcept {
    return panel_ ? panel_->ContainerFor(index) : nullptr;
}

void ListView::MoveSelectionBy(int delta, bool extend) noexcept {
    if (rows_.empty()) {
        return;
    }
    const std::size_t base = selected_ != kNoItemIndex ? selected_ : 0;
    const int next = std::clamp(
        static_cast<int>(base) + delta, 0, static_cast<int>(rows_.size()) - 1);
    // Shift continues the range from the anchor, the same as a Shift click.
    if (extend && selection_mode_ == ListSelectionMode::Multiple) {
        ExtendSelectionTo(static_cast<std::size_t>(next));
    } else {
        SetSelectedIndex(static_cast<std::size_t>(next));
    }
}

int ListView::PageStep() const noexcept {
    if (row_height_ <= 0.0f) {
        return 1;
    }
    const float viewport = scroll_ ? scroll_->Bounds().height : 0.0f;
    const int rows = static_cast<int>(viewport / row_height_);
    // A page keeps one row of context, like the platform list boxes do.
    return rows > 1 ? rows - 1 : 1;
}

void ListView::SelectAll() noexcept {
    if (selection_mode_ != ListSelectionMode::Multiple || rows_.empty()) {
        return;
    }
    std::vector<std::size_t> all;
    all.reserve(rows_.size());
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        all.push_back(index);
    }
    const std::size_t focus = selected_ != kNoItemIndex ? selected_ : 0;
    ApplySelection(std::move(all), focus);
}

bool ListView::OnItemKeyDown(std::size_t index, unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool control = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
    switch (key) {
        case VK_UP:
            MoveSelectionBy(-1, shift);
            return true;
        case VK_DOWN:
            MoveSelectionBy(1, shift);
            return true;
        case VK_PRIOR:
            MoveSelectionBy(-PageStep(), shift);
            return true;
        case VK_NEXT:
            MoveSelectionBy(PageStep(), shift);
            return true;
        case VK_HOME:
            if (rows_.empty()) {
                SetSelectedIndex(kNoItemIndex);
            } else if (shift && selection_mode_ == ListSelectionMode::Multiple) {
                ExtendSelectionTo(0);
            } else {
                SetSelectedIndex(0);
            }
            return true;
        case VK_END:
            if (rows_.empty()) {
                SetSelectedIndex(kNoItemIndex);
            } else if (shift && selection_mode_ == ListSelectionMode::Multiple) {
                ExtendSelectionTo(rows_.size() - 1);
            } else {
                SetSelectedIndex(rows_.size() - 1);
            }
            return true;
        case VK_RETURN:
            SetSelectedIndex(index);
            return true;
        case VK_SPACE:
            // In multiple mode Space flips one row, the keyboard equivalent of
            // a Ctrl click; otherwise it selects the row.
            if (selection_mode_ == ListSelectionMode::Multiple) {
                ToggleSelectedIndex(index);
            } else {
                SetSelectedIndex(index);
            }
            return true;
        case 'A':
            if (control && selection_mode_ == ListSelectionMode::Multiple) {
                SelectAll();
                return true;
            }
            return false;
        default:
            return false;
    }
}

bool ListView::OnItemKeyUp(std::size_t, unsigned int) noexcept {
    return false;
}

void ListView::UpdateRealizedSelection() noexcept {
    const auto range = panel_->VisibleRange();
    if (range.first == kNoItemIndex) {
        return;
    }
    for (std::size_t index = range.first;
         index <= range.second && index < rows_.size();
         ++index) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            static_cast<ListViewItem*>(container)->SetSelected(IsSelected(index));
        }
    }
}

void ListView::NotifySelection() noexcept {
    if (selection_changed_) {
        selection_changed_(selected_);
    }
}

Size ListView::MeasureOverride(Size available) noexcept {
    // The host measures the panel before it arranges it, so the content width
    // has to be settled here for the horizontal scrollbar to appear in time.
    if (!columns_.empty()) {
        UpdateColumnLayout(available.width);
    }
    const float header = HeaderHeight();
    float height = available.height;
    if (height > kUnboundedHeight) {
        height = header + row_height_ *
                 static_cast<float>(std::min<std::size_t>(rows_.size(), 10));
    }
    if (header > 0.0f && header_) {
        header_->Measure(Size{available.width, header});
    }
    const float content = (std::max)(0.0f, height - header);
    scroll_->Measure(Size{available.width, content});
    return Size{available.width, height};
}

Size ListView::ArrangeOverride(Size final_size) noexcept {
    const float header = HeaderHeight();
    UpdateColumnLayout(final_size.width);
    ArrangeHeader();
    const float content = (std::max)(0.0f, final_size.height - header);
    scroll_->Arrange(Rect{bounds_.x, bounds_.y + header, final_size.width, content});
    // Rows realized before this arrange still carry the previous widths.
    SyncRealizedColumns();
    return final_size;
}

void ListView::PaintContent(ID2D1RenderTarget* target) noexcept {
    if (header_ && HeaderHeight() > 0.0f) {
        // A horizontal scroll can move the header under the viewport edge, so
        // it is arranged against the current offset and clipped to the list.
        ArrangeHeader();
        PushContentClip(target);
        header_->Paint(target);
        PopContentClip(target);
    }
    scroll_->Paint(target);
}

Element* ListView::HitTestOverride(Point point) noexcept {
    if (!Contains(point)) {
        return nullptr;
    }
    // The header is part of the list, not of the scrolling content, so a click
    // above the rows never reaches a row container.
    if (point.y < bounds_.y + HeaderHeight()) {
        if (header_) {
            ArrangeHeader();
            return header_->HitTest(point);
        }
        return this;
    }
    return scroll_->HitTest(point);
}

void ListView::CollectChildren(std::vector<Element*>& elements) noexcept {
    if (header_ && HeaderHeight() > 0.0f) {
        elements.push_back(header_.Get());
    }
    elements.push_back(scroll_.Get());
}

void ListView::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (IsEnabled()) {
        elements.push_back(this);
    }
}

bool ListView::IsFocusable() const noexcept {
    return IsEnabled();
}

bool ListView::OnKeyDown(unsigned int key) noexcept {
    if (!IsEnabled()) {
        return false;
    }
    const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool control = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
    switch (key) {
        case VK_UP:
            MoveSelectionBy(-1, shift);
            return true;
        case VK_DOWN:
            MoveSelectionBy(1, shift);
            return true;
        case VK_PRIOR:
            MoveSelectionBy(-PageStep(), shift);
            return true;
        case VK_NEXT:
            MoveSelectionBy(PageStep(), shift);
            return true;
        case VK_HOME:
            if (rows_.empty()) {
                SetSelectedIndex(kNoItemIndex);
            } else if (shift && selection_mode_ == ListSelectionMode::Multiple) {
                ExtendSelectionTo(0);
            } else {
                SetSelectedIndex(0);
            }
            return true;
        case VK_END:
            if (rows_.empty()) {
                SetSelectedIndex(kNoItemIndex);
            } else if (shift && selection_mode_ == ListSelectionMode::Multiple) {
                ExtendSelectionTo(rows_.size() - 1);
            } else {
                SetSelectedIndex(rows_.size() - 1);
            }
            return true;
        case VK_RETURN:
        case VK_SPACE:
            if (selected_ == kNoItemIndex && !rows_.empty()) {
                SetSelectedIndex(0);
            }
            return true;
        case 'A':
            if (control && selection_mode_ == ListSelectionMode::Multiple) {
                SelectAll();
                return true;
            }
            return false;
        default:
            return false;
    }
}

bool ListView::OnKeyUp(unsigned int) noexcept {
    return false;
}

AccessibleRole ListView::AccessibilityRole() const noexcept {
    return AccessibleRole::List;
}

std::wstring ListView::AccessibilityName() const {
    return Element::AccessibilityName();
}

bool ListView::HasAccessibilitySelection() const noexcept {
    return true;
}

bool ListView::AccessibilityCanSelectMultiple() const noexcept {
    return selection_mode_ == ListSelectionMode::Multiple;
}

bool ListView::AccessibilityIsSelectionRequired() const noexcept {
    return false;
}

void ListView::CollectAccessibilitySelection(std::vector<Element*>& elements) noexcept {
    for (std::size_t index : selection_) {
        Element* container = panel_->ContainerFor(index);
        if (container != nullptr) {
            elements.push_back(container);
        }
    }
}

}  // namespace nopeui
