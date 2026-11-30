#include "nopeui/markup/xaml.h"

#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/menu_bar.h"

#include "xaml_internal.h"
#include "xaml_loader.h"

namespace nopeui {
namespace xaml {
namespace detail {

// Menu construction: context menu items and menu bar commands.

bool Loader::BuildMenuItems(const Node& node, Element& element){
    auto* menu = dynamic_cast<ContextMenu*>(&element);
    if (menu == nullptr) {
        return Fail(node, "internal ContextMenu mismatch");
    }
    for (const Node& child : node.children) {
        const std::wstring local = LocalName(child.name);
        if (EndsWith(local, L".Items")) {
            for (const Node& item : child.children) {
                if (!AddMenuItem(item, menu)) {
                    return false;
                }
            }
            continue;
        }
        if (!AddMenuItem(child, menu)) {
            return false;
        }
    }
    return true;
}

bool Loader::BuildMenuBar(const Node& node, Element& element){
    auto* bar = dynamic_cast<MenuBar*>(&element);
    if (bar == nullptr) {
        return Fail(node, "internal MenuBar mismatch");
    }
    for (const Node& menu_node : node.children) {
        if (LocalName(menu_node.name) != L"Menu") {
            return Fail(menu_node, "MenuBar expects Menu elements");
        }
        const std::wstring title = AttributeValue(menu_node, L"Title");
        if (title.empty()) {
            return Fail(menu_node, "Menu requires Title");
        }
        std::vector<MenuCommand> commands;
        for (const Node& item_node : menu_node.children) {
            if (LocalName(item_node.name) != L"Item") {
                return Fail(item_node, "Menu expects Item elements");
            }
            MenuCommand command;
            command.text = Trim(item_node.text);
            if (const Attribute* attribute = FindAttribute(item_node, L"Text");
                attribute != nullptr) {
                command.text = attribute->value;
            }
            if (command.text.empty()) {
                return Fail(item_node, "Menu Item requires Text");
            }
            if (const Attribute* attribute = FindAttribute(item_node, L"Click");
                attribute != nullptr) {
                if (!context_.resolve_event) {
                    return Fail(item_node, "Click requires a handler resolver");
                }
                EventHandler resolved = context_.resolve_event(attribute->value);
                if (!resolved) {
                    return Fail(item_node, "event handler was not found");
                }
                const std::wstring handler_name(attribute->value);
                command.handler = [resolved, handler_name, bar] {
                    EventArgs args;
                    args.event = L"Click";
                    args.handler = handler_name;
                    args.sender = bar;
                    resolved(args);
                };
            }
            commands.push_back(std::move(command));
        }
        bar->AddMenu(title, std::move(commands));
    }
    return true;
}

bool Loader::AddMenuItem(const Node& node, ContextMenu* menu){        if (LocalName(node.name) != L"Item") {
        return Fail(node, "ContextMenu expects Item elements");
    }
    std::wstring text = Trim(node.text);
    if (const Attribute* attribute = FindAttribute(node, L"Text"); attribute != nullptr) {
        text = attribute->value;
    }
    if (text.empty()) {
        return Fail(node, "ContextMenu Item requires Text");
    }
    std::function<void()> handler;
    if (const Attribute* attribute = FindAttribute(node, L"Click"); attribute != nullptr) {
        if (!context_.resolve_event) {
            return Fail(node, "Click requires a handler resolver");
        }
        EventHandler resolved = context_.resolve_event(attribute->value);
        if (!resolved) {
            return Fail(node, "event handler was not found");
        }
        Element* sender = menu;
        const std::wstring handler_name(attribute->value);
        handler = [resolved, sender, handler_name] {
            EventArgs args;
            args.event = L"Click";
            args.handler = handler_name;
            args.sender = sender;
            resolved(args);
        };
    }
    menu->AddItem(std::move(text), std::move(handler));
    return true;
}

}  // namespace detail
}  // namespace xaml
}  // namespace nopeui
