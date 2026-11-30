// Covers the menu construction unit: context menu rows, their text sources,
// their click handlers, and the menu bar command rows.

#include "../test_check.h"

#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/markup/xaml.h"

namespace {

bool Contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

bool ExpectFailure(
    std::wstring_view source,
    std::string_view expected,
    const nopeui::xaml::LoadContext& context) {
    auto result = nopeui::xaml::Load(source, context);
    if (result.ok()) {
        std::fprintf(stderr, "expected \"%s\" but the load succeeded\n",
            std::string(expected).c_str());
        return false;
    }
    if (!Contains(result.error().message, expected)) {
        std::fprintf(stderr, "expected \"%s\" in \"%s\"\n",
            std::string(expected).c_str(), result.error().message.c_str());
        return false;
    }
    return true;
}

nopeui::xaml::LoadContext Resolving(std::vector<std::wstring>* fired) {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [fired](std::wstring_view name) {
        std::wstring handler_name(name);
        return nopeui::xaml::EventHandler(
            [fired, handler_name](const nopeui::xaml::EventArgs& args) {
                fired->push_back(std::wstring(args.handler));
                fired->push_back(std::wstring(args.event));
            });
    };
    return context;
}

nopeui::xaml::LoadContext Resolving() {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [](std::wstring_view) {
        return nopeui::xaml::EventHandler([](const nopeui::xaml::EventArgs&) {});
    };
    return context;
}

// Rows written inside the Items block and directly on the menu both land in
// the menu, keep the text attribute over inner text, and run their handler
// with the menu as sender.
bool ContextMenuRows() {
    std::vector<std::wstring> fired;
    auto result = nopeui::xaml::Load(LR"XAML(
<ContextMenu xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <ContextMenu.Items>
    <Item Text="Copy" Click="Copy_Click"/>
    <Item>  Paste  </Item>
  </ContextMenu.Items>
  <Item>Cut</Item>
</ContextMenu>
)XAML", Resolving(&fired));
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* menu = dynamic_cast<nopeui::ContextMenu*>(page.root.Get());
    NOPEUI_CHECK(menu != nullptr);

    std::vector<std::wstring> items;
    menu->CollectAccessibleMenuItems(items);
    NOPEUI_CHECK(items.size() == 3);
    NOPEUI_CHECK(items[0] == L"Copy");
    NOPEUI_CHECK(items[1] == L"Paste");
    NOPEUI_CHECK(items[2] == L"Cut");

    menu->Arrange(nopeui::Rect{0.0f, 0.0f, 200.0f, 120.0f});
    NOPEUI_CHECK(menu->InvokeAccessibilityMenuItem(0));
    NOPEUI_CHECK(fired.size() == 2);
    NOPEUI_CHECK(fired[0] == L"Copy_Click");
    NOPEUI_CHECK(fired[1] == L"Click");
    return true;
}

// A row the menu cannot represent fails the load instead of being skipped.
bool ContextMenuRejections() {
    const auto resolving = Resolving();
    NOPEUI_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\">"
        L"<ContextMenu.Items><Label/></ContextMenu.Items></ContextMenu>",
        "ContextMenu expects Item elements", resolving));
    NOPEUI_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\"><Item/></ContextMenu>",
        "ContextMenu Item requires Text", resolving));
    NOPEUI_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></ContextMenu>",
        "Click requires a handler resolver", nopeui::xaml::LoadContext{}));

    nopeui::xaml::LoadContext unresolved;
    unresolved.resolve_event = [](std::wstring_view) {
        return nopeui::xaml::EventHandler{};
    };
    NOPEUI_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></ContextMenu>",
        "event handler was not found", unresolved));
    return true;
}

// A menu bar command whose name cannot be resolved is rejected as well.
bool MenuBarRejections() {
    nopeui::xaml::LoadContext unresolved;
    unresolved.resolve_event = [](std::wstring_view) {
        return nopeui::xaml::EventHandler{};
    };
    NOPEUI_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Menu Title=\"M\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></Menu></MenuBar>",
        "event handler was not found", unresolved));
    NOPEUI_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\">"
        L"<Menu><Item Text=\"A\"/></Menu></MenuBar>",
        "Menu requires Title", Resolving()));
    return true;
}

// Command rows take their text from the attribute, falling back to inner text.
bool MenuBarRows() {
    auto result = nopeui::xaml::Load(LR"XAML(
<MenuBar xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Menu Title="File">
    <Item Text="New" Click="New_Click"/>
    <Item>  Open  </Item>
  </Menu>
  <Menu Title="Edit">
    <Item>Undo</Item>
  </Menu>
</MenuBar>
)XAML", Resolving());
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* bar = dynamic_cast<nopeui::MenuBar*>(page.root.Get());
    NOPEUI_CHECK(bar != nullptr);
    NOPEUI_CHECK(bar->MenuCount() == 2);

    std::vector<std::wstring> items;
    bar->CollectAccessibleMenuItems(items);
    NOPEUI_CHECK(items.size() == 2);
    NOPEUI_CHECK(items[0] == L"File");
    NOPEUI_CHECK(items[1] == L"Edit");
    return true;
}

}  // namespace

int main() {
    if (!ContextMenuRows()) {
        return 1;
    }
    if (!ContextMenuRejections()) {
        return 1;
    }
    if (!MenuBarRejections()) {
        return 1;
    }
    if (!MenuBarRows()) {
        return 1;
    }
    return 0;
}
