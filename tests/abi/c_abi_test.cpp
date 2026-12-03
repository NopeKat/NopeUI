#include "../test_check.h"

#include <cstdint>
#include <string>

#include <Windows.h>

#include "nopeui_c/nopeui.h"

namespace {

int32_t g_clicks = 0;
uint32_t g_last_event_size = 0;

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

    // One frame, laid out and written out.
    const std::wstring path = TempPath(L"nopeui_c_abi.png");
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES);
    ::DeleteFileW(path.c_str());

    NOPEUI_CHECK(nopeui_window_run(window) == NOPEUI_OK);

    NOPEUI_CHECK(nopeui_window_close(window) == NOPEUI_OK);
    nopeui_shutdown();
    return 0;
}
