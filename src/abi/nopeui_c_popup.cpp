// layered surfaces: dialogs, flyouts, menus and tooltips.

#include "nopeui_c_internal.h"

using namespace nopeui_c_detail;

extern "C" {

nopeui_result nopeui_content_dialog_create(nopeui_window window,
                                           nopeui_content_dialog* dialog) {
    if (window == nullptr || dialog == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "window and output are required");
    }
    if (!window->content) {
        return Fail(NOPEUI_ERROR_STATE, "the window needs content before a dialog");
    }
    Ref<nopeui::ContentDialog> created = nopeui::ContentDialog::Create();
    created->AddRef();
    Element* raw = created.Get();
    g_dialogs[raw] = DialogState{window, 0, {}, {}};
    created->SetOnResult([raw](nopeui::ContentDialogResult result) {
        const auto found = g_dialogs.find(raw);
        if (found == g_dialogs.end()) {
            return;
        }
        const int index = result == nopeui::ContentDialogResult::Primary
                              ? 0
                              : (result == nopeui::ContentDialogResult::Secondary ? 1 : 2);
        nopeui_event_fn callback = found->second.handlers[index];
        if (callback == nullptr) {
            return;
        }
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(raw);
        callback(found->second.users[index], &event);
    });
    *dialog = ToNode(raw);
    return Succeed();
}

nopeui_result nopeui_content_dialog_set_title(nopeui_content_dialog dialog,
                                              nopeui_str title) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->SetTitle(Widen(title));
    return Succeed();
}

nopeui_result nopeui_content_dialog_set_message(nopeui_content_dialog dialog,
                                                nopeui_str message) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->SetMessage(Widen(message));
    return Succeed();
}

nopeui_result nopeui_content_dialog_add_button(nopeui_content_dialog dialog,
                                               nopeui_str text,
                                               nopeui_event_fn callback, void* user) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    const auto found = g_dialogs.find(target);
    if (found == g_dialogs.end()) {
        return Fail(NOPEUI_ERROR_STATE, "the dialog was not created by this ABI");
    }
    DialogState& state = found->second;
    if (state.buttons >= 3) {
        return Fail(NOPEUI_ERROR_STATE, "a dialog takes at most three buttons");
    }
    const std::wstring caption = Widen(text);
    switch (state.buttons) {
        case 0:
            target->SetPrimaryButtonText(caption);
            break;
        case 1:
            target->SetSecondaryButtonText(caption);
            break;
        default:
            target->SetCloseButtonText(caption);
            break;
    }
    state.handlers[state.buttons] = callback;
    state.users[state.buttons] = user;
    ++state.buttons;
    return Succeed();
}

nopeui_result nopeui_content_dialog_show(nopeui_content_dialog dialog) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    const auto found = g_dialogs.find(target);
    if (found == g_dialogs.end() || found->second.window == nullptr) {
        return Fail(NOPEUI_ERROR_STATE, "the dialog lost its host window");
    }
    nopeui_window window = found->second.window;
    if (!window->content) {
        return Fail(NOPEUI_ERROR_STATE, "the host window has no content");
    }
    EnsurePopupLayer(window);
    target->Show(*window->content.Get());
    return Succeed();
}

nopeui_result nopeui_content_dialog_close(nopeui_content_dialog dialog) {
    auto* target = dynamic_cast<nopeui::ContentDialog*>(ToElement(dialog));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a dialog");
    }
    target->Hide();
    return Succeed();
}

nopeui_result nopeui_flyout_create(nopeui_flyout* flyout) {
    if (flyout == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout output is required");
    }
    Ref<Element> created = nopeui::Flyout::Create();
    created->AddRef();
    *flyout = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_flyout_set_content(nopeui_flyout flyout, nopeui_node content) {
    auto* target = dynamic_cast<nopeui::Flyout*>(ToElement(flyout));
    if (target == nullptr || content == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout and content are required");
    }
    target->SetContent(Ref<Element>(ToElement(content)));
    return Succeed();
}

nopeui_result nopeui_flyout_show_at(nopeui_flyout flyout, nopeui_node anchor) {
    if (flyout == nullptr || anchor == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout and anchor are required");
    }
    Element* popup = ToElement(flyout);
    popup->AddRef();
    nopeui_window owner = WindowOf(ToElement(anchor));
    EnsurePopupLayer(owner);
    g_popups[popup] = owner;
    ToElement(anchor)->RequestPopup(Ref<Element>(popup), nopeui::Point{});
    return Succeed();
}

nopeui_result nopeui_flyout_close(nopeui_flyout flyout) {
    if (flyout == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "flyout must not be null");
    }
    Element* popup = ToElement(flyout);
    const auto entry = g_popups.find(popup);
    if (entry == g_popups.end()) {
        return Fail(NOPEUI_ERROR_NOT_FOUND, "the flyout was never shown");
    }
    nopeui_window owner = entry->second;
    g_popups.erase(entry);
    if (owner == nullptr) {
        return Fail(NOPEUI_ERROR_NOT_SUPPORTED,
                    "the anchor does not belong to a window");
    }
    // A headless window hosts the layer inside the ABI, so dismissing it is a
    // state change here instead of a message to a host window.
    if (owner->overlay) {
        DismissPopupLayer(owner);
        return Succeed();
    }
    // An offscreen window has no popup layer, so nothing was ever on screen and
    // forgetting the record is the whole dismissal.
    if (nopeui::abi::HostWindowOf(owner->surface) == nullptr) {
        return Succeed();
    }
    return nopeui_window_close_popup(owner);
}

nopeui_result nopeui_menu_flyout_create(nopeui_menu_flyout* menu) {
    if (menu == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "menu output is required");
    }
    Ref<Element> created = nopeui::ContextMenu::Create();
    created->AddRef();
    *menu = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_menu_flyout_add_item(nopeui_menu_flyout menu, nopeui_str text,
                                          nopeui_event_fn callback, void* user) {
    auto* target = dynamic_cast<nopeui::ContextMenu*>(ToElement(menu));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a menu flyout");
    }
    Element* self = ToElement(menu);
    target->AddItem(Widen(text), [self, callback, user]() {
        if (callback == nullptr) {
            return;
        }
        nopeui_event event{};
        event.size = sizeof(nopeui_event);
        event.kind = NOPEUI_EVENT_CLICK;
        event.target = ToNode(self);
        callback(user, &event);
    });
    return Succeed();
}

nopeui_result nopeui_menu_flyout_add_separator(nopeui_menu_flyout menu) {
    auto* target = dynamic_cast<nopeui::ContextMenu*>(ToElement(menu));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a menu flyout");
    }
    target->AddSeparator();
    return Succeed();
}

nopeui_result nopeui_tooltip_create(nopeui_tooltip* tooltip) {
    if (tooltip == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "tooltip output is required");
    }
    Ref<Element> created = nopeui::ToolTip::Create(L"");
    created->AddRef();
    *tooltip = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_tooltip_set_text(nopeui_tooltip tooltip, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ToolTip*>(ToElement(tooltip));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a tooltip");
    }
    target->SetText(Widen(text));
    return Succeed();
}


}  // extern "C"
