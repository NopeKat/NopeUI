// The window owns the theme: a switch pushes the palette into the element tree,
// re-applies the theme resource bindings, re-lays out and repaints. This is the
// path the gallery theme buttons take, and it used to have no test at all.

#include "../test_check.h"

#include <utility>

#include <Windows.h>

#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/element.h"
#include "nopeui/platform/window.h"
#include "nopeui/theme/theme.h"

int main() {
    auto result = nopeui::Window::Create(260, 180, u"NopeUI Theme Test");
    if (!result.ok()) {
        return 1;
    }
    auto window = std::move(result).value();
    // Software rendering keeps the case free of a hardware device.
    window->SetSoftwareRender(true);

    auto panel = nopeui::StackPanel::Create();
    auto label = nopeui::Label::Create(L"Accent text");
    panel->Add(nopeui::Ref<nopeui::Element>(label));
    // A binding resolved from the palette takes its value again on every switch.
    NOPEUI_CHECK(label->BindThemeResource(L"Foreground", L"Accent"));
    window->SetContent(nopeui::Ref<nopeui::Element>(panel));

    window->SetTheme(nopeui::DarkTheme());
    NOPEUI_CHECK(window->GetTheme().background == 0x202020u);
    NOPEUI_CHECK(label->Foreground() == 0x60CDFFu);
    NOPEUI_CHECK(window->FrameCount() >= 1);

    window->SetTheme(nopeui::HighContrastTheme());
    NOPEUI_CHECK(window->GetTheme().accent == 0xFFFF00u);
    NOPEUI_CHECK(label->Foreground() == 0xFFFF00u);
    NOPEUI_CHECK(label->Foreground() == window->GetTheme().accent);

    window->SetTheme(nopeui::LightTheme());
    NOPEUI_CHECK(label->Foreground() == window->GetTheme().accent);
    NOPEUI_CHECK(window->GetTheme().accent == 0x0067C0u);

    window->RenderFrame();
    NOPEUI_CHECK(window->FrameCount() >= 2);

    window->Close();
    // With the window closed there is no device left; a switch only touches the
    // tree and must not reach for one.
    window->SetTheme(nopeui::DarkTheme());
    NOPEUI_CHECK(window->GetTheme().background == 0x202020u);
    NOPEUI_CHECK(label->Foreground() == 0x60CDFFu);

    return 0;
}
