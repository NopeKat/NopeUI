#ifndef NOPEUI_CONTROLS_CONTEXT_MENU_H_
#define NOPEUI_CONTROLS_CONTEXT_MENU_H_

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Small drop-down action list shown by the window on right click. Items are
// data rows rather than a visual tree so the menu stays cheap to open.
class ContextMenu : public Element {
public:
    static Ref<ContextMenu> Create() noexcept;

    void AddItem(std::wstring text, std::function<void()> handler) noexcept;
    // A row with a check mark in the gutter, for a menu that mirrors a state.
    void AddCheckedItem(std::wstring text, bool checked, std::function<void()> handler) noexcept;
    // A row whose check mark flips on activation. The handler sees the state
    // after the flip, and reopening the menu keeps the new state.
    void AddToggleItem(std::wstring text, bool checked,
                       std::function<void(bool)> handler) noexcept;
    void AddSeparator() noexcept;

    // Opens below the anchor, or at an offset from its bottom left corner.
    void ShowAt(Element& anchor) noexcept;
    void ShowAt(Element& anchor, Point offset) noexcept;

    // Type for every row; a ComboBox forwards its caption style so the open
    // list matches the closed one. Rows keep their 30 DIP height.
    void SetTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& TextStyle() const noexcept {
        return text_style_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ContextMenu";
    }

    void CollectAccessibleMenuItems(std::vector<std::wstring>& items) const noexcept override;
    Rect AccessibilityMenuItemBounds(std::size_t index) const noexcept override;
    bool InvokeAccessibilityMenuItem(std::size_t index) noexcept override;

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerMove(Point point) noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnWheel(int delta) noexcept override;
    void OnPopupOpened() noexcept override;
    bool IsFocusable() const noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;

private:
    struct Item {
        std::wstring text;
        std::unique_ptr<graphics::TextRun> run;
        std::function<void()> handler;
        std::function<void(bool)> toggle;
        bool checked = false;
        bool separator = false;
    };

    ContextMenu() noexcept = default;

    void AddRow(std::wstring text, bool checked, std::function<void()> handler, bool separator);
    void RebuildRuns() noexcept;
    int ItemAt(Point point) const noexcept;
    void Activate(int index) noexcept;
    void EnsureVisible(int index) noexcept;
    float ContentHeight() const noexcept;
    float MaxScroll() const noexcept;
    float RowTop(std::size_t index) const noexcept;
    float RowHeight(std::size_t index) const noexcept;
    bool HasChecks() const noexcept;
    int NextSelectable(int from, int step) const noexcept;

    std::vector<Item> items_;
    graphics::TextStyle text_style_{};
    std::uint32_t hovered_ = 0xffffffffu;
    float scroll_ = 0.0f;
    bool pressed_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_CONTEXT_MENU_H_
