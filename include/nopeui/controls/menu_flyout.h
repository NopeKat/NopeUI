#ifndef NOPEUI_CONTROLS_MENU_FLYOUT_H_
#define NOPEUI_CONTROLS_MENU_FLYOUT_H_

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/layout/element.h"

namespace nopeui {

class ContextMenu;

// Menu attached to a button or any other element. The rows are kept here and a
// context menu is built for each open, so the flyout owns the toggle state
// while the popup layer keeps handling placement, dismissal and keyboard.
//
// The element that opens it must outlive the open popup.
class MenuFlyout : public RefCounted {
public:
    static Ref<MenuFlyout> Create() noexcept;

    void AddItem(std::wstring text, std::function<void()> handler);
    // A row with a check mark. The handler sees the state after the toggle.
    void AddToggleItem(std::wstring text, bool checked, std::function<void(bool)> handler);
    void AddSeparator();

    std::size_t RowCount() const noexcept {
        return rows_.size();
    }
    bool ToggleState(std::size_t row) const noexcept;
    void SetToggleState(std::size_t row, bool checked) noexcept;

    // Opens below the anchor, or at an offset from its bottom left corner.
    void ShowAt(Element& anchor) noexcept;
    void ShowAt(Element& anchor, Point offset) noexcept;

private:
    MenuFlyout() noexcept = default;

    struct Row {
        std::wstring text;
        std::function<void(bool)> toggle;
        bool checked = false;
        bool separator = false;
    };

    Ref<ContextMenu> BuildMenu();

    std::vector<Row> rows_;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_MENU_FLYOUT_H_
