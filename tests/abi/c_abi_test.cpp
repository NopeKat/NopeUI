#include "../test_check.h"

#include <cstdint>
#include <string>

#include <Windows.h>

#include "nopeui_c/nopeui.h"
#include "nopeui_c/platform.h"

namespace {

int32_t g_clicks = 0;
uint32_t g_last_event_size = 0;

void OnInput(nopeui_window /*window*/, int32_t /*kind*/, double /*x*/, double /*y*/,
             int32_t /*key*/, double /*wheel*/, void* /*user*/) {}

int32_t OnClick(void* user, const nopeui_event* event) {
    if (user != nullptr) {
        *static_cast<int32_t*>(user) += 1;
    }
    if (event != nullptr && event->kind == NOPEUI_EVENT_CLICK) {
        g_last_event_size = event->size;
    }
    return 0;
}

std::wstring TempPath(const wchar_t* name) {
    wchar_t directory[MAX_PATH] = {};
    if (::GetTempPathW(MAX_PATH, directory) == 0) {
        return std::wstring(name);
    }
    return std::wstring(directory) + name;
}

nopeui_str Text(const wchar_t* text) {
    return nopeui_str_from_utf16(reinterpret_cast<const nopeui_char16*>(text));
}

}  // namespace

int main() {
    int32_t major = -1;
    int32_t minor = -1;
    nopeui_abi_version(&major, &minor);
    NOPEUI_CHECK(major == NOPEUI_C_ABI_MAJOR);
    NOPEUI_CHECK(minor == NOPEUI_C_ABI_MINOR);

    NOPEUI_CHECK(nopeui_init(nullptr) == NOPEUI_OK);

    // Strings survive the trip and free exactly once.
    nopeui_str copy{};
    NOPEUI_CHECK(nopeui_str_copy(Text(L"hello"), &copy) == NOPEUI_OK);
    NOPEUI_CHECK(copy.size == 5);
    NOPEUI_CHECK(copy.data != nullptr && copy.data[0] == u'h');
    nopeui_str_free(&copy);
    NOPEUI_CHECK(copy.data == nullptr && copy.size == 0);

    nopeui_window_desc desc = NOPEUI_WINDOW_DESC_INIT;
    desc.width = 320.0;
    desc.height = 240.0;
    desc.title = Text(L"C ABI");
    nopeui_window window = nullptr;
    NOPEUI_CHECK(nopeui_window_create(&desc, &window) == NOPEUI_OK);
    NOPEUI_CHECK(window != nullptr);

    nopeui_node root = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"stack_panel"), &root) == NOPEUI_OK);

    nopeui_button button = nullptr;
    NOPEUI_CHECK(nopeui_button_create(&button) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_button_set_text(button, Text(L"Run")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_button_on_click(button, OnClick, &g_clicks) == NOPEUI_OK);

    nopeui_node label = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_set_str(label, Text(L"Text"), Text(L"Hello from C")) ==
                 NOPEUI_OK);

    nopeui_node bogus = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"nope"), &bogus) == NOPEUI_ERROR_NOT_FOUND);
    NOPEUI_CHECK(bogus == nullptr);
    NOPEUI_CHECK(nopeui_node_append_child(button, label) == NOPEUI_ERROR_NOT_SUPPORTED);

    // The parent takes ownership, so these handles are not released below.
    NOPEUI_CHECK(nopeui_node_append_child(root, button) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_append_child(root, label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_child_count(root) == 2);
    NOPEUI_CHECK(nopeui_node_child(root, 0) == button);

    nopeui_value width{};
    width.kind = NOPEUI_VALUE_NUMBER;
    width.as.number = 180.0;
    nopeui_prop props[1];
    props[0].name = Text(L"Width");
    props[0].value = width;
    NOPEUI_CHECK(nopeui_node_apply(button, props, 1) == NOPEUI_OK);

    double applied = 0.0;
    NOPEUI_CHECK(nopeui_node_get_number(button, Text(L"Width"), &applied) == NOPEUI_OK);
    NOPEUI_CHECK(applied == 180.0);

    nopeui_prop missing[1];
    missing[0].name = Text(L"NotAProperty");
    missing[0].value = width;
    NOPEUI_CHECK(nopeui_node_apply(button, missing, 1) == NOPEUI_ERROR_NOT_FOUND);

    NOPEUI_CHECK(nopeui_window_set_content(window, root) == NOPEUI_OK);

    // A font write flows through the same property path as everything else.
    nopeui_prop font[1];
    font[0].name = Text(L"FontSize");
    font[0].value.kind = NOPEUI_VALUE_NUMBER;
    font[0].value.as.number = 18.0;
    NOPEUI_CHECK(nopeui_node_apply(button, font, 1) == NOPEUI_OK);

    nopeui_str dump{};
    NOPEUI_CHECK(nopeui_node_dump(window ? nopeui_window_content(window) : nullptr,
                                  &dump) == NOPEUI_OK);
    const std::wstring lines(reinterpret_cast<const wchar_t*>(dump.data), dump.size);
    NOPEUI_CHECK(lines.find(L"StackPanel") != std::wstring::npos);
    NOPEUI_CHECK(lines.find(L"Button") != std::wstring::npos);

    // Collections are driven by index, so the binding never marshals arrays.
    nopeui_combo_box combo = nullptr;
    NOPEUI_CHECK(nopeui_combo_box_create(&combo) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_combo_box_add_item(combo, Text(L"Red")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_combo_box_add_item(combo, Text(L"Green")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_combo_box_set_selected(combo, 1) == NOPEUI_OK);
    int32_t chosen = -1;
    NOPEUI_CHECK(nopeui_combo_box_selected(combo, &chosen) == NOPEUI_OK);
    NOPEUI_CHECK(chosen == 1);
    NOPEUI_CHECK(nopeui_combo_box_set_selected(combo, 7) == NOPEUI_ERROR_INVALID_ARGUMENT);

    nopeui_list_box list = nullptr;
    NOPEUI_CHECK(nopeui_list_box_create(&list) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_list_box_add_item(list, Text(L"One")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_list_box_add_item(list, Text(L"Two")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_list_box_set_selected(list, 0) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_list_box_clear_items(list) == NOPEUI_OK);

    nopeui_slider slider = nullptr;
    NOPEUI_CHECK(nopeui_slider_create(&slider) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_slider_set_range(slider, 0.0, 10.0) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_slider_set_value(slider, 4.0) == NOPEUI_OK);
    double slider_value = 0.0;
    NOPEUI_CHECK(nopeui_slider_value(slider, &slider_value) == NOPEUI_OK);
    NOPEUI_CHECK(slider_value == 4.0);

    nopeui_progress_bar bar = nullptr;
    NOPEUI_CHECK(nopeui_progress_bar_create(&bar) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_progress_bar_set_value(bar, 0.5) == NOPEUI_OK);

    nopeui_tooltip tip = nullptr;
    NOPEUI_CHECK(nopeui_tooltip_create(&tip) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_tooltip_set_text(tip, Text(L"Hint")) == NOPEUI_OK);

    // Menus keep their own rows, so the handler is stored with the row.
    nopeui_menu_flyout menu = nullptr;
    NOPEUI_CHECK(nopeui_menu_flyout_create(&menu) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_menu_flyout_add_item(menu, Text(L"Copy"), OnClick, &g_clicks) ==
                 NOPEUI_OK);
    NOPEUI_CHECK(nopeui_menu_flyout_add_separator(menu) == NOPEUI_OK);

    nopeui_flyout flyout = nullptr;
    NOPEUI_CHECK(nopeui_flyout_create(&flyout) == NOPEUI_OK);
    // Dismissal is routed to the window the anchor lives in, and an offscreen
    // window never put the popup on screen, so closing it is just bookkeeping.
    NOPEUI_CHECK(nopeui_flyout_close(flyout) == NOPEUI_ERROR_NOT_FOUND);
    NOPEUI_CHECK(nopeui_flyout_show_at(flyout, button) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_flyout_close(flyout) == NOPEUI_OK);
    // A second close has nothing left to dismiss.
    NOPEUI_CHECK(nopeui_flyout_close(flyout) == NOPEUI_ERROR_NOT_FOUND);

    // A dialog binds to its host window at creation time.
    nopeui_content_dialog dialog = nullptr;
    NOPEUI_CHECK(nopeui_content_dialog_create(window, &dialog) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_set_title(dialog, Text(L"Confirm")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_set_message(dialog, Text(L"Really?")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_add_button(dialog, Text(L"OK"), OnClick,
                                                  &g_clicks) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_show(dialog) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_close(dialog) == NOPEUI_OK);

    // Structure changes go through the container, and a removed node comes back
    // to the caller with a fresh reference.
    nopeui_node extra = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &extra) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_insert_child(root, 1, extra) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_child_count(root) == 3);
    NOPEUI_CHECK(nopeui_node_child(root, 1) == extra);
    NOPEUI_CHECK(nopeui_node_remove_child(root, extra) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_child_count(root) == 2);
    NOPEUI_CHECK(nopeui_node_insert_child(root, 9, extra) == NOPEUI_ERROR_INVALID_ARGUMENT);
    NOPEUI_CHECK(nopeui_node_remove_child(root, extra) == NOPEUI_ERROR_NOT_FOUND);
    nopeui_node_release(extra);

    nopeui_str dump2{};
    NOPEUI_CHECK(nopeui_node_dump(nopeui_window_content(window), &dump2) == NOPEUI_OK);

    // One frame, laid out and written out.
    const std::wstring path = TempPath(L"nopeui_c_abi.png");
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES);
    ::DeleteFileW(path.c_str());

    NOPEUI_CHECK(nopeui_window_run(window) == NOPEUI_OK);

    // The built-in backend is a real packet, not a bypass.
    const nopeui_platform* active = nopeui_platform_current();
    NOPEUI_CHECK(active != nullptr);
    NOPEUI_CHECK(active->name != nullptr && std::string(active->name) == "offscreen");
    NOPEUI_CHECK((active->capabilities & NOPEUI_CAP_SURFACE) != 0);
    NOPEUI_CHECK(active->surface != nullptr);

    nopeui_platform broken{};
    broken.size = sizeof(broken) - 1;
    NOPEUI_CHECK(nopeui_platform_set(&broken, nullptr) == NOPEUI_ERROR_INVALID_ARGUMENT);
    NOPEUI_CHECK(nopeui_platform_set(nullptr, nullptr) == NOPEUI_ERROR_INVALID_ARGUMENT);

    // A headless window hosts its popup layer in the ABI, so dismissing is a
    // no-op that succeeds instead of a call into a window that is not there.
    NOPEUI_CHECK(nopeui_window_close_popup(window) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_native(window) == nullptr);

    // The schema is what a binding generator reads instead of guessing names.
    nopeui_str schema{};
    NOPEUI_CHECK(nopeui_schema_json(&schema) == NOPEUI_OK);
    const std::wstring schema_text(reinterpret_cast<const wchar_t*>(schema.data),
                                   schema.size);
    NOPEUI_CHECK(schema_text.find(L"\"name\":\"button\"") != std::wstring::npos);
    NOPEUI_CHECK(schema_text.find(L"\"name\":\"Width\"") != std::wstring::npos);
    NOPEUI_CHECK(schema_text.find(L"\"affects_measure\"") != std::wstring::npos);
    nopeui_str_free(&schema);

    NOPEUI_CHECK(nopeui_window_close(window) == NOPEUI_OK);

    // A windowed backend is reachable by name and does not pretend to be
    // offscreen. It builds its surface only when told to show, so the suite
    // stays headless.
    const nopeui_platform* native = nopeui_platform_builtin(Text(L"win32"));
    NOPEUI_CHECK(native != nullptr);
    NOPEUI_CHECK(native->name != nullptr && std::string(native->name) == "win32");
    NOPEUI_CHECK((native->capabilities & NOPEUI_CAP_INPUT) != 0);
    NOPEUI_CHECK(native->surface != nullptr);
    NOPEUI_CHECK(nopeui_platform_builtin(Text(L"cocoa")) == nullptr);
    NOPEUI_CHECK(nopeui_platform_set(native, nullptr) == NOPEUI_OK);

    nopeui_window_desc native_desc = NOPEUI_WINDOW_DESC_INIT;
    native_desc.title = Text(L"NopeUI ABI");
    native_desc.width = 400.0;
    native_desc.height = 300.0;
    nopeui_window headless = nullptr;
    NOPEUI_CHECK(nopeui_window_create(&native_desc, &headless) == NOPEUI_OK);
    nopeui_node headless_label = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &headless_label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_set_content(headless, headless_label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_on_input(headless, OnInput, nullptr) == NOPEUI_OK);
    // Nothing is shown, so no native surface exists yet and no pixels come back.
    NOPEUI_CHECK(nopeui_window_render_png(headless, Text(L"unused.png")) ==
                 NOPEUI_ERROR_NOT_SUPPORTED);
    NOPEUI_CHECK(nopeui_window_native(headless) == nullptr);
    // An offscreen window has no popup layer; a windowed one only after showing.
    NOPEUI_CHECK(nopeui_window_close_popup(headless) == NOPEUI_ERROR_NOT_SUPPORTED);
    NOPEUI_CHECK(nopeui_window_close(headless) == NOPEUI_OK);
    nopeui_shutdown();
    return 0;
}
