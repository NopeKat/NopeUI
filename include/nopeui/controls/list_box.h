#ifndef NOPEUI_CONTROLS_LIST_BOX_H_
#define NOPEUI_CONTROLS_LIST_BOX_H_

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/controls/virtual_scroll_host.h"
#include "nopeui/controls/virtualizing_panel.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Single-selection list over a fixed-height virtualizing panel. Items are
// plain strings for now; the container factory and binder are already the
// seam a templated or data-bound list can grow into.
class ListBox : public Element, public VirtualScrollHost {
public:
    static Ref<ListBox> Create() noexcept;

    // External mode is for a ListBox hosted by a ScrollViewer: the viewer owns
    // the wheel and the offset, while the list still realizes only the rows in
    // the viewport.
    void SetExternalScroll(bool external) noexcept;
    bool ExternalScroll() const noexcept {
        return external_scroll_;
    }
    bool HandlesOwnScroll() const noexcept override {
        return !external_scroll_;
    }
    void SetExternalViewport(
        Size viewport,
        float offset_x,
        float offset_y) noexcept override;

    void SetItems(std::vector<std::wstring> items) noexcept;
    // Optional leading glyph for every row, parallel to SetItems. A shorter or
    // empty vector leaves the remaining rows text-only.
    void SetItemIcons(std::vector<std::wstring> icons) noexcept;
    void SetItemCount(std::size_t count) noexcept;
    std::size_t ItemCount() const noexcept {
        return items_.size();
    }
    void SetItemText(std::size_t index, std::wstring text) noexcept;
    const std::wstring& ItemText(std::size_t index) const noexcept;

    void SetItemHeight(float height) noexcept;
    float ItemHeight() const noexcept;

    // Type for every row, including rows the panel realizes later. Rows keep
    // their fixed height, so this changes the text size only.
    void SetItemTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& ItemTextStyle() const noexcept {
        return item_text_style_;
    }

    void SetSelectedIndex(std::size_t index) noexcept;
    std::size_t SelectedIndex() const noexcept {
        return selected_;
    }
    void ClearSelection() noexcept;
    void SetOnSelectionChanged(std::function<void(std::size_t)> handler) {
        selection_changed_ = std::move(handler);
    }

    void SetScrollOffset(float offset) noexcept;
    float ScrollOffset() const noexcept;
    void ScrollIndexIntoView(std::size_t index) noexcept;

    Element* ContainerFor(std::size_t index) const noexcept;

    // Used by ListBoxItem keyboard and accessibility paths.
    bool OnItemKeyDown(std::size_t index, unsigned int key) noexcept;
    bool OnItemKeyUp(std::size_t index, unsigned int key) noexcept;

    std::wstring_view TypeName() const noexcept override {
        return L"ListBox";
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
    ListBox() noexcept = default;

    void Initialize() noexcept;
    void MoveSelection(int delta) noexcept;
    void UpdateRealizedSelection() noexcept;
    void NotifySelection() noexcept;

    Ref<VirtualizingPanel> panel_;
    std::vector<std::wstring> items_;
    std::vector<std::wstring> icons_;
    std::function<void(std::size_t)> selection_changed_;
    std::size_t selected_ = kNoItemIndex;
    float item_height_ = 32.0f;
    graphics::TextStyle item_text_style_{};
    Size external_viewport_{};
    bool external_scroll_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_LIST_BOX_H_
