// The ABI against a platform package that owns no desktop.
//
// Everything here would fail without a window manager if the ABI insisted on
// the built-in backends: the fake platform forwards surfaces to the offscreen
// renderer, so windows, painting and pixels can be checked on a build machine.
#include <Windows.h>

#include <string>

#include "../test_check.h"
#include "fake_platform.h"
#include "nopeui_c/nopeui.h"

namespace {

nopeui_str Text(const wchar_t* text) {
    return nopeui_str_from_utf16(reinterpret_cast<const nopeui_char16*>(text));
}

std::wstring TempPath(const wchar_t* name) {
    wchar_t directory[MAX_PATH] = {};
    if (::GetTempPathW(MAX_PATH, directory) == 0) {
        return name;
    }
    return std::wstring(directory) + name;
}

}  // namespace

int main() {
    nopeui::test::FakeReset();
    NOPEUI_CHECK(nopeui_init(nullptr) == NOPEUI_OK);

    // A host supplied backend becomes the active one, and it declares headless
    // surfaces so the engine knows it may paint before anything is shown.
    NOPEUI_CHECK(nopeui_platform_set(nopeui::test::FakePlatform(), nullptr) == NOPEUI_OK);
    const nopeui_platform* active = nopeui_platform_current();
    NOPEUI_CHECK(active != nullptr);
    NOPEUI_CHECK(std::string(active->name) == "fake");
    NOPEUI_CHECK((active->capabilities & NOPEUI_CAP_HEADLESS_SURFACE) != 0);

    nopeui_window_desc desc = NOPEUI_WINDOW_DESC_INIT;
    desc.title = Text(L"Fake host");
    nopeui_window window = nullptr;
    NOPEUI_CHECK(nopeui_window_create(&desc, &window) == NOPEUI_OK);

    nopeui_node root = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"stack_panel"), &root) == NOPEUI_OK);
    nopeui_node label = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_set_str(label, Text(L"Text"), Text(L"Offline")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_append_child(root, label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_set_content(window, root) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_content(window) == root);

    // Showing a headless window is a state change, not a compositor wait.
    NOPEUI_CHECK(nopeui_window_show(window) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui::test::FakePresentCount() == 0);

    const std::wstring path = TempPath(L"nopeui_fake_platform.png");
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES);
    ::DeleteFileW(path.c_str());
    NOPEUI_CHECK(nopeui::test::FakePresentCount() == 1);

    // The loop is the fake's own: it returns instead of pumping messages.
    NOPEUI_CHECK(nopeui_window_run(window) == NOPEUI_OK);

    // Painting a window that was never shown still works on a headless backend.
    nopeui_window second = nullptr;
    nopeui_window_desc other = NOPEUI_WINDOW_DESC_INIT;
    NOPEUI_CHECK(nopeui_window_create(&other, &second) == NOPEUI_OK);
    nopeui_node content = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &content) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_set_content(second, content) == NOPEUI_OK);
    const std::wstring second_path = TempPath(L"nopeui_fake_hidden.png");
    NOPEUI_CHECK(nopeui_window_render_png(second, Text(second_path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(::GetFileAttributesW(second_path.c_str()) != INVALID_FILE_ATTRIBUTES);
    ::DeleteFileW(second_path.c_str());
    NOPEUI_CHECK(nopeui::test::FakePresentCount() == 2);

    NOPEUI_CHECK(nopeui_window_close(second) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_close(window) == NOPEUI_OK);
    nopeui_shutdown();
    return 0;
}
