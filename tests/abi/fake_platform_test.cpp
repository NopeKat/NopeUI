// The ABI against a platform package that owns no desktop.
//
// Everything here would fail without a window manager if the ABI insisted on
// the built-in backends: the fake platform forwards surfaces to the offscreen
// renderer, so windows, painting and pixels can be checked on a build machine.
#include <Windows.h>

#include <fstream>
#include <iterator>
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

std::string ReadAll(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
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

    // The package brought its own text stack, and the engine shaped and painted
    // through it instead of the built-in DirectWrite run.
    NOPEUI_CHECK(nopeui::test::FakeTextShapeCount() > 0);
    NOPEUI_CHECK(nopeui::test::FakeTextDrawCount() > 0);
    NOPEUI_CHECK(nopeui::test::FakeTextDrawSawTarget());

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

    // The layer above the content belongs to the ABI when the backend is
    // headless, so a dialog is painted into the PNG and dismissed here.
    const std::wstring base_path = TempPath(L"nopeui_fake_base.png");
    const std::wstring dialog_path = TempPath(L"nopeui_fake_dialog.png");
    const std::wstring closed_path = TempPath(L"nopeui_fake_closed.png");
    const std::wstring flyout_path = TempPath(L"nopeui_fake_flyout.png");
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(base_path.c_str())) == NOPEUI_OK);
    const std::string base = ReadAll(base_path);
    NOPEUI_CHECK(!base.empty());

    nopeui_content_dialog dialog = nullptr;
    NOPEUI_CHECK(nopeui_content_dialog_create(window, &dialog) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_set_title(dialog, Text(L"Offline")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_set_message(dialog, Text(L"No desktop.")) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_add_button(dialog, Text(L"OK"), nullptr, nullptr) ==
                 NOPEUI_OK);
    NOPEUI_CHECK(nopeui_content_dialog_show(dialog) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(dialog_path.c_str())) == NOPEUI_OK);
    const std::string with_dialog = ReadAll(dialog_path);
    NOPEUI_CHECK(with_dialog != base);

    NOPEUI_CHECK(nopeui_content_dialog_close(dialog) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(closed_path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(ReadAll(closed_path) == base);

    // An anchored flyout follows the same path: its anchor owns the layer, and
    // closing it returns the frame to the content alone.
    nopeui_flyout flyout = nullptr;
    NOPEUI_CHECK(nopeui_flyout_create(&flyout) == NOPEUI_OK);
    nopeui_node flyout_body = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"stack_panel"), &flyout_body) == NOPEUI_OK);
    nopeui_node flyout_text = nullptr;
    NOPEUI_CHECK(nopeui_node_create(Text(L"label"), &flyout_text) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_set_str(flyout_text, Text(L"Text"), Text(L"In a flyout")) ==
                 NOPEUI_OK);
    NOPEUI_CHECK(nopeui_node_append_child(flyout_body, flyout_text) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_flyout_set_content(flyout, flyout_body) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_flyout_show_at(flyout, label) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(flyout_path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(ReadAll(flyout_path) != base);
    NOPEUI_CHECK(nopeui_flyout_close(flyout) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_render_png(window, Text(closed_path.c_str())) == NOPEUI_OK);
    NOPEUI_CHECK(ReadAll(closed_path) == base);

    // Menus and tooltips are built through the same layer, so creating them
    // without a desktop must still register their items.
    nopeui_menu_flyout menu = nullptr;
    NOPEUI_CHECK(nopeui_menu_flyout_create(&menu) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_menu_flyout_add_item(menu, Text(L"Copy"), nullptr, nullptr) ==
                 NOPEUI_OK);
    NOPEUI_CHECK(nopeui_menu_flyout_add_separator(menu) == NOPEUI_OK);
    nopeui_tooltip tooltip = nullptr;
    NOPEUI_CHECK(nopeui_tooltip_create(&tooltip) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_tooltip_set_text(tooltip, Text(L"Hint")) == NOPEUI_OK);

    for (const std::wstring& scratch :
         {base_path, dialog_path, closed_path, flyout_path}) {
        ::DeleteFileW(scratch.c_str());
    }

    NOPEUI_CHECK(nopeui_window_close(second) == NOPEUI_OK);
    NOPEUI_CHECK(nopeui_window_close(window) == NOPEUI_OK);
    nopeui_shutdown();
    return 0;
}
