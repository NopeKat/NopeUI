// typed constructors and setters for the plain controls.

#include "nopeui_c_internal.h"

using namespace nopeui_c_detail;

extern "C" {

nopeui_result nopeui_button_create(nopeui_button* button) {
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "button output is required");
    }
    Ref<Element> created = nopeui::Button::Create(L"");
    created->AddRef();
    *button = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_button_set_text(nopeui_button button, nopeui_str text) {
    if (dynamic_cast<nopeui::Button*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a button");
    }
    // The caption is a regular property, so it takes the same write path.
    return nopeui_node_set_str(button, nopeui_str_from_utf16(u"Text"), text);
}

nopeui_result nopeui_button_on_click(nopeui_button button, nopeui_event_fn callback,
                                     void* user) {
    return nopeui_node_on(button, NOPEUI_EVENT_CLICK, callback, user);
}

nopeui_result nopeui_toggle_button_create(nopeui_toggle_button* button) {
    if (button == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "button output is required");
    }
    Ref<Element> created = nopeui::ToggleButton::Create(L"");
    created->AddRef();
    *button = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_toggle_button_set_text(nopeui_toggle_button button,
                                            nopeui_str text) {
    if (dynamic_cast<nopeui::ToggleButton*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a toggle button");
    }
    return nopeui_node_set_str(button, nopeui_str_from_utf16(u"Text"), text);
}

nopeui_result nopeui_toggle_button_set_checked(nopeui_toggle_button button,
                                               int32_t checked) {
    if (dynamic_cast<nopeui::ToggleButton*>(ToElement(button)) == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a toggle button");
    }
    return nopeui_node_set_bool(button, nopeui_str_from_utf16(u"IsChecked"), checked);
}

nopeui_result nopeui_text_box_create(nopeui_text_box* text_box) {
    if (text_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "text box output is required");
    }
    Ref<Element> created = nopeui::TextBox::Create();
    created->AddRef();
    *text_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_text_box_set_text(nopeui_text_box text_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    target->SetText(Widen(text));
    return Succeed();
}

nopeui_result nopeui_text_box_get_text(nopeui_text_box text_box, nopeui_str* text) {
    if (text == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "text output is required");
    }
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    *text = Borrow(target->Text());
    return Succeed();
}

nopeui_result nopeui_text_box_set_placeholder(nopeui_text_box text_box,
                                              nopeui_str text) {
    auto* target = dynamic_cast<nopeui::TextBox*>(ToElement(text_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a text box");
    }
    target->SetPlaceholder(Widen(text));
    return Succeed();
}

nopeui_result nopeui_combo_box_create(nopeui_combo_box* combo_box) {
    if (combo_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "combo box output is required");
    }
    Ref<Element> created = nopeui::ComboBox::Create();
    created->AddRef();
    *combo_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_combo_box_add_item(nopeui_combo_box combo_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    std::vector<std::wstring> items;
    items.reserve(target->ItemCount() + 1);
    for (std::size_t index = 0; index < target->ItemCount(); ++index) {
        items.push_back(target->ItemText(index));
    }
    items.push_back(Widen(text));
    target->SetItems(std::move(items));
    return Succeed();
}

nopeui_result nopeui_combo_box_clear_items(nopeui_combo_box combo_box) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    target->SetItems({});
    return Succeed();
}

nopeui_result nopeui_combo_box_set_selected(nopeui_combo_box combo_box,
                                            int32_t index) {
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    if (index < 0) {
        target->ClearSelection();
        return Succeed();
    }
    if (static_cast<std::size_t>(index) >= target->ItemCount()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    target->SetSelectedIndex(static_cast<std::size_t>(index));
    return Succeed();
}

nopeui_result nopeui_combo_box_selected(nopeui_combo_box combo_box, int32_t* index) {
    if (index == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index output is required");
    }
    auto* target = dynamic_cast<nopeui::ComboBox*>(ToElement(combo_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a combo box");
    }
    const std::size_t selected = target->SelectedIndex();
    *index = selected == nopeui::ComboBox::kNoSelection
                 ? -1
                 : static_cast<int32_t>(selected);
    return Succeed();
}

nopeui_result nopeui_list_box_create(nopeui_list_box* list_box) {
    if (list_box == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "list box output is required");
    }
    Ref<Element> created = nopeui::ListBox::Create();
    created->AddRef();
    *list_box = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_list_box_add_item(nopeui_list_box list_box, nopeui_str text) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    std::vector<std::wstring> items;
    items.reserve(target->ItemCount() + 1);
    for (std::size_t index = 0; index < target->ItemCount(); ++index) {
        items.push_back(target->ItemText(index));
    }
    items.push_back(Widen(text));
    target->SetItems(std::move(items));
    return Succeed();
}

nopeui_result nopeui_list_box_clear_items(nopeui_list_box list_box) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    target->SetItems({});
    return Succeed();
}

nopeui_result nopeui_list_box_set_selected(nopeui_list_box list_box, int32_t index) {
    auto* target = dynamic_cast<nopeui::ListBox*>(ToElement(list_box));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a list box");
    }
    if (index < 0) {
        target->ClearSelection();
        return Succeed();
    }
    if (static_cast<std::size_t>(index) >= target->ItemCount()) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "index is out of range");
    }
    target->SetSelectedIndex(static_cast<std::size_t>(index));
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_create(nopeui_scroll_viewer* viewer) {
    if (viewer == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "scroll viewer output is required");
    }
    Ref<Element> created = nopeui::ScrollViewer::Create();
    created->AddRef();
    *viewer = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_set_content(nopeui_scroll_viewer viewer,
                                               nopeui_node content) {
    auto* target = dynamic_cast<nopeui::ScrollViewer*>(ToElement(viewer));
    if (target == nullptr || content == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "viewer and content are required");
    }
    target->SetChild(Ref<Element>(ToElement(content)));
    return Succeed();
}

nopeui_result nopeui_scroll_viewer_scroll_to(nopeui_scroll_viewer viewer, double x,
                                             double y) {
    auto* target = dynamic_cast<nopeui::ScrollViewer*>(ToElement(viewer));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a scroll viewer");
    }
    target->SetHorizontalOffset(static_cast<float>(x));
    target->SetVerticalOffset(static_cast<float>(y));
    return Succeed();
}

nopeui_result nopeui_slider_create(nopeui_slider* slider) {
    if (slider == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "slider output is required");
    }
    Ref<Element> created = nopeui::Slider::Create();
    created->AddRef();
    *slider = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_slider_set_range(nopeui_slider slider, double minimum,
                                      double maximum) {
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    target->SetRange(minimum, maximum);
    return Succeed();
}

nopeui_result nopeui_slider_set_value(nopeui_slider slider, double value) {
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    target->SetValue(value);
    return Succeed();
}

nopeui_result nopeui_slider_value(nopeui_slider slider, double* value) {
    if (value == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "value output is required");
    }
    auto* target = dynamic_cast<nopeui::Slider*>(ToElement(slider));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a slider");
    }
    *value = target->Value();
    return Succeed();
}

nopeui_result nopeui_progress_bar_create(nopeui_progress_bar* progress_bar) {
    if (progress_bar == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "progress bar output is required");
    }
    Ref<Element> created = nopeui::ProgressBar::Create();
    created->AddRef();
    *progress_bar = ToNode(created.Get());
    return Succeed();
}

nopeui_result nopeui_progress_bar_set_value(nopeui_progress_bar progress_bar,
                                            double value) {
    auto* target = dynamic_cast<nopeui::ProgressBar*>(ToElement(progress_bar));
    if (target == nullptr) {
        return Fail(NOPEUI_ERROR_INVALID_ARGUMENT, "handle is not a progress bar");
    }
    target->SetValue(static_cast<float>(value));
    return Succeed();
}


}  // extern "C"
