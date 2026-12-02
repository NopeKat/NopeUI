#include <string_view>
#include <utility>

#include <Windows.h>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/platform/window.h"
#include "nopeui/theme/theme.h"

// Designer shell: a window that hosts the future designer surface. The document
// model, canvas, selection, and property panel are not wired yet; this target
// exists so the delivery artifact and its build path stay real.
int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR command_line_ptr, _In_ int) {
    auto result = nopeui::Window::Create(1280, 800, u"NopeUI Designer");
    if (!result.ok()) {
        return 1;
    }

    auto window = std::move(result).value();

    auto stack = nopeui::StackPanel::Create(8.0f);
    stack->Add(nopeui::Label::Create(L"NopeUI Designer"));
    stack->Add(nopeui::Label::Create(
        L"Shell only: the document model, canvas, and property panel are not wired yet."));

    // A plain Border owns the theme background, so the placeholder scene the
    // window draws by default stays hidden behind the content.
    auto page = nopeui::Border::Create();
    page->SetPadding(nopeui::Thickness{24.0f, 24.0f, 24.0f, 24.0f});
    page->SetChild(stack);
    window->SetCustomTitleBar(true);
    window->SetContent(page);

    const std::wstring_view command_line =
        command_line_ptr != nullptr ? std::wstring_view(command_line_ptr) : std::wstring_view{};
    if (command_line.find(L"--light") != std::wstring_view::npos) {
        window->SetTheme(nopeui::LightTheme());
    }
    if (command_line.find(L"--dark") != std::wstring_view::npos) {
        window->SetTheme(nopeui::DarkTheme());
    }

    window->Show();
    auto loop = nopeui::RunMessageLoop();
    if (!loop.ok()) {
        return 1;
    }
    return loop.value();
}
