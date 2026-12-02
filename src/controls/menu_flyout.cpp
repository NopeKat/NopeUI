#include "nopeui/controls/menu_flyout.h"

#include <utility>

#include "nopeui/controls/context_menu.h"

namespace nopeui {

Ref<MenuFlyout> MenuFlyout::Create() noexcept {
    return Ref<MenuFlyout>(new MenuFlyout());
}

void MenuFlyout::AddItem(std::wstring text, std::function<void()> handler) {
    Row row;
    row.text = std::move(text);
    if (handler) {
        row.toggle = [handler = std::move(handler)](bool) { handler(); };
    }
    rows_.push_back(std::move(row));
}

void MenuFlyout::AddToggleItem(
    std::wstring text,
    bool checked,
    std::function<void(bool)> handler) {
    Row row;
    row.text = std::move(text);
    row.checked = checked;
    row.toggle = std::move(handler);
    rows_.push_back(std::move(row));
}

void MenuFlyout::AddSeparator() {
    Row row;
    row.separator = true;
    rows_.push_back(std::move(row));
}

bool MenuFlyout::ToggleState(std::size_t row) const noexcept {
    return row < rows_.size() && rows_[row].checked;
}

void MenuFlyout::SetToggleState(std::size_t row, bool checked) noexcept {
    if (row < rows_.size()) {
        rows_[row].checked = checked;
    }
}

Ref<ContextMenu> MenuFlyout::BuildMenu() {
    auto menu = ContextMenu::Create();
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        Row& row = rows_[index];
        if (row.separator) {
            menu->AddSeparator();
            continue;
        }
        if (!row.toggle) {
            menu->AddItem(row.text, std::function<void()>());
            continue;
        }
        // The toggle state lives on the flyout, so the row is rebuilt with the
        // new check mark the next time the menu opens.
        menu->AddCheckedItem(
            row.text,
            row.checked,
            [this, index] {
                if (index >= rows_.size()) {
                    return;
                }
                Row& target = rows_[index];
                target.checked = !target.checked;
                if (target.toggle) {
                    auto handler = target.toggle;
                    handler(target.checked);
                }
            });
    }
    return menu;
}

void MenuFlyout::ShowAt(Element& anchor) noexcept {
    ShowAt(anchor, Point{});
}

void MenuFlyout::ShowAt(Element& anchor, Point offset) noexcept {
    if (rows_.empty()) {
        return;
    }
    const Rect bounds = anchor.Bounds();
    Ref<Element> menu = BuildMenu();
    anchor.RequestPopup(std::move(menu), Point{bounds.x + offset.x, bounds.Bottom() + offset.y});
}

}  // namespace nopeui
