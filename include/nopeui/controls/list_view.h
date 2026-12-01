#ifndef NOPEUI_CONTROLS_LIST_VIEW_H_
#define NOPEUI_CONTROLS_LIST_VIEW_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/virtualizing_panel.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

class ListView;

// One data row: a primary title on the left and a secondary detail on the
// right. The row element is recycled by the same container generator the list
// box uses.
struct ListViewRow {
    std::wstring title;
    std::wstring detail;
};

class ListViewItem : public Element {
public:
    static Ref<ListViewItem> Create() noexcept;

    void SetRow(const ListViewRow& row) noexcept;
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

    ListViewRow row_;
    std::unique_ptr<graphics::TextRun> title_run_;
    std::unique_ptr<graphics::TextRun> detail_run_;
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
    void SetRowCount(std::size_t count) noexcept;
    std::size_t RowCount() const noexcept {
        return rows_.size();
    }
    void SetRow(std::size_t index, ListViewRow row) noexcept;
    const ListViewRow& Row(std::size_t index) const noexcept;

    void SetRowHeight(float height) noexcept;
    float RowHeight() const noexcept {
        return row_height_;
    }

    void SetSelectedIndex(std::size_t index) noexcept;
    std::size_t SelectedIndex() const noexcept {
        return selected_;
    }
    void ClearSelection() noexcept;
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
    void MoveSelection(int delta) noexcept;
    void UpdateRealizedSelection() noexcept;
    void NotifySelection() noexcept;

    Ref<ScrollViewer> scroll_;
    Ref<VirtualizingPanel> panel_;
    std::vector<ListViewRow> rows_;
    std::function<void(std::size_t)> selection_changed_;
    std::size_t selected_ = kNoItemIndex;
    float row_height_ = 36.0f;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_LIST_VIEW_H_
