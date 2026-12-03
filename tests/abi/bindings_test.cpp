#include "../test_check.h"

#include <string>

#include "nopeui_c/nopeui.h"
#include "nopeui_c/nopeui_bindings.h"

namespace {

nopeui_str Text(const wchar_t* text) {
    return nopeui_str_from_utf16(reinterpret_cast<const nopeui_char16*>(text));
}

}  // namespace

// The generated header is committed, so this also proves the generator's output
// compiles and speaks to the real exports.
int main() {
    NOPEUI_CHECK(nopeui_init(nullptr) == NOPEUI_OK);

    nopeui_node button = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"button"), &button) == NOPEUI_OK);

    const nopeui_bindings::button_props props{button};
    NOPEUI_CHECK(props.SetText(Text(L"Save")) == NOPEUI_OK);
    NOPEUI_CHECK(props.SetWidth(120.0) == NOPEUI_OK);
    NOPEUI_CHECK(props.SetIsEnabled(true) == NOPEUI_OK);
    NOPEUI_CHECK(props.SetForeground(0xFF112233u) == NOPEUI_OK);
    NOPEUI_CHECK(props.SetMargin(1.0, 2.0, 3.0, 4.0) == NOPEUI_OK);

    nopeui_str text{};
    NOPEUI_CHECK(nopeui_node_get_str(button, Text(L"Text"), &text) == NOPEUI_OK);
    NOPEUI_CHECK(std::wstring(reinterpret_cast<const wchar_t*>(text.data), text.size) ==
                 L"Save");

    double width = 0.0;
    NOPEUI_CHECK(nopeui_node_get_number(button, Text(L"Width"), &width) == NOPEUI_OK);
    NOPEUI_CHECK(width > 119.0 && width < 121.0);

    int32_t enabled = 0;
    NOPEUI_CHECK(nopeui_node_get_bool(button, Text(L"IsEnabled"), &enabled) ==
                 NOPEUI_OK);
    NOPEUI_CHECK(enabled == 1);

    // A property the C ABI cannot write stays out of the wrapper instead of
    // silently writing the wrong value kind.
    NOPEUI_CHECK(nopeui_node_set_number(button, Text(L"Foreground"), 1.0) !=
                 NOPEUI_OK);

    // Color and thickness survive the round trip as their own kinds.
    uint32_t argb = 0;
    NOPEUI_CHECK(nopeui_node_get_color(button, Text(L"Foreground"), &argb) ==
                 NOPEUI_OK);
    NOPEUI_CHECK((argb & 0x00FFFFFFu) == 0x00112233u);

    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    NOPEUI_CHECK(nopeui_node_get_thickness(button, Text(L"Margin"), &left, &top,
                                           &right, &bottom) == NOPEUI_OK);
    NOPEUI_CHECK(left == 1.0 && top == 2.0 && right == 3.0 && bottom == 4.0);

    NOPEUI_CHECK(nopeui_node_get_thickness(button, Text(L"Width"), &left, &top,
                                           &right, &bottom) ==
                 NOPEUI_ERROR_INVALID_ARGUMENT);

    nopeui_node_release(button);
    nopeui_shutdown();
    return 0;
}
