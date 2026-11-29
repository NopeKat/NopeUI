#include "../test_check.h"

#include <cstdint>
#include <string>

#include "nopeui/properties/property_value.h"
#include "nopeui/theme/theme.h"

namespace {

int CheckResource(
    const nopeui::Theme& theme,
    const wchar_t* key,
    std::uint32_t expected) {
    nopeui::PropertyValue value;
    NOPEUI_CHECK(theme.FindThemeResource(key, &value));
    NOPEUI_CHECK(value.Type() == nopeui::PropertyValueType::Color);
    std::uint32_t color = 0;
    NOPEUI_CHECK(value.AsColor(&color));
    NOPEUI_CHECK(color == expected);
    return 0;
}

int CheckLight() {
    const nopeui::Theme& theme = nopeui::LightTheme();
    NOPEUI_CHECK(theme.background == 0xF3F3F3);
    NOPEUI_CHECK(theme.surface == 0xFFFFFF);
    NOPEUI_CHECK(theme.surface_border == 0xE1E1E1);
    NOPEUI_CHECK(theme.text == 0x1B1B1B);
    NOPEUI_CHECK(theme.text_secondary == 0x5F5F5F);
    NOPEUI_CHECK(theme.accent == 0x0067C0);
    NOPEUI_CHECK(theme.button == 0xEBEBEB);
    NOPEUI_CHECK(theme.button_hover == 0xE2E2E2);
    NOPEUI_CHECK(theme.button_pressed == 0xD4D4D4);
    NOPEUI_CHECK(theme.button_border == 0xCFCFCF);
    NOPEUI_CHECK(theme.text_disabled == 0x9A9A9A);
    NOPEUI_CHECK(theme.button_disabled == 0xF0F0F0);
    NOPEUI_CHECK(theme.button_disabled_border == 0xDFDFDF);
    NOPEUI_CHECK(theme.scrollbar_track == 0xE8E8E8);
    NOPEUI_CHECK(theme.scrollbar_thumb == 0xC0C0C0);
    return 0;
}

int CheckPalette(const nopeui::Theme& theme) {
    NOPEUI_CHECK(CheckResource(theme, L"Background", theme.background) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"Surface", theme.surface) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"SurfaceBorder", theme.surface_border) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"Text", theme.text) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"TextSecondary", theme.text_secondary) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"Accent", theme.accent) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"Button", theme.button) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ButtonHover", theme.button_hover) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ButtonPressed", theme.button_pressed) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ButtonBorder", theme.button_border) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"TextDisabled", theme.text_disabled) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ButtonDisabled", theme.button_disabled) == 0);
    NOPEUI_CHECK(
        CheckResource(
            theme,
            L"ButtonDisabledBorder",
            theme.button_disabled_border) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ScrollbarTrack", theme.scrollbar_track) == 0);
    NOPEUI_CHECK(CheckResource(theme, L"ScrollbarThumb", theme.scrollbar_thumb) == 0);

    nopeui::PropertyValue value;
    NOPEUI_CHECK(!theme.FindThemeResource(L"Missing", &value));
    NOPEUI_CHECK(!theme.FindThemeResource(L"", &value));
    NOPEUI_CHECK(!theme.FindThemeResource(L"background", &value));
    return 0;
}

}  // namespace

int main() {
    NOPEUI_CHECK(CheckLight() == 0);

    const nopeui::Theme& light = nopeui::LightTheme();
    NOPEUI_CHECK(CheckPalette(light) == 0);

    const nopeui::Theme& dark = nopeui::DarkTheme();
    NOPEUI_CHECK(dark.background == 0x202020);
    NOPEUI_CHECK(dark.surface == 0x2B2B2B);
    NOPEUI_CHECK(dark.surface_border == 0x3A3A3A);
    NOPEUI_CHECK(dark.text == 0xFFFFFF);
    NOPEUI_CHECK(dark.text_secondary == 0xC8C8C8);
    NOPEUI_CHECK(dark.accent == 0x60CDFF);
    NOPEUI_CHECK(dark.button == 0x333333);
    NOPEUI_CHECK(dark.button_hover == 0x3D3D3D);
    NOPEUI_CHECK(dark.button_pressed == 0x2A2A2A);
    NOPEUI_CHECK(dark.button_border == 0x4A4A4A);
    NOPEUI_CHECK(dark.text_disabled == 0x8A8A8A);
    NOPEUI_CHECK(dark.button_disabled == 0x2B2B2B);
    NOPEUI_CHECK(dark.button_disabled_border == 0x3A3A3A);
    NOPEUI_CHECK(dark.scrollbar_track == 0x303030);
    NOPEUI_CHECK(dark.scrollbar_thumb == 0x5A5A5A);
    NOPEUI_CHECK(CheckPalette(dark) == 0);

    const nopeui::Theme& contrast = nopeui::HighContrastTheme();
    NOPEUI_CHECK(contrast.background == 0x000000);
    NOPEUI_CHECK(contrast.surface == 0x000000);
    NOPEUI_CHECK(contrast.surface_border == 0xFFFFFF);
    NOPEUI_CHECK(contrast.text == 0xFFFFFF);
    NOPEUI_CHECK(contrast.text_secondary == 0xFFFFFF);
    NOPEUI_CHECK(contrast.accent == 0xFFFF00);
    NOPEUI_CHECK(contrast.button == 0x000000);
    NOPEUI_CHECK(contrast.button_hover == 0x1A1A1A);
    NOPEUI_CHECK(contrast.button_pressed == 0x333333);
    NOPEUI_CHECK(contrast.button_border == 0xFFFFFF);
    NOPEUI_CHECK(contrast.text_disabled == 0x00FF00);
    NOPEUI_CHECK(contrast.button_disabled == 0x000000);
    NOPEUI_CHECK(contrast.button_disabled_border == 0x00FF00);
    NOPEUI_CHECK(contrast.scrollbar_track == 0x000000);
    NOPEUI_CHECK(contrast.scrollbar_thumb == 0xFFFFFF);
    NOPEUI_CHECK(CheckPalette(contrast) == 0);

    // The themes are process-wide singletons, so repeated calls share storage.
    NOPEUI_CHECK(&nopeui::LightTheme() == &light);
    NOPEUI_CHECK(&nopeui::DarkTheme() == &dark);
    NOPEUI_CHECK(&nopeui::HighContrastTheme() == &contrast);

    // A default-constructed theme is the light palette.
    nopeui::Theme plain;
    NOPEUI_CHECK(plain.background == light.background);
    NOPEUI_CHECK(plain.accent == light.accent);
    NOPEUI_CHECK(plain.scrollbar_thumb == light.scrollbar_thumb);

    // The system theme follows "AppsUseLightTheme" and only returns one of the
    // two base palettes; the exact one depends on the machine settings.
    const nopeui::Theme system = nopeui::SystemTheme();
    const bool is_light = system.background == light.background &&
                          system.text == light.text;
    const bool is_dark = system.background == dark.background &&
                         system.text == dark.text;
    NOPEUI_CHECK(is_light || is_dark);

    return 0;
}
