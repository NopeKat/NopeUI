// Covers the palette the system setting maps to, without changing the machine
// setting: both values of AppsUseLightTheme are checked directly.

#include "../test_check.h"

#include "nopeui/theme/theme.h"

#include "theme/theme_internal.h"

namespace {

bool MapsZeroToDark() {
    const nopeui::Theme dark = nopeui::ThemeForAppsUseLightTheme(0);
    NOPEUI_CHECK(dark.background == nopeui::DarkTheme().background);
    NOPEUI_CHECK(dark.text == nopeui::DarkTheme().text);
    NOPEUI_CHECK(dark.accent == nopeui::DarkTheme().accent);
    return true;
}

bool MapsOneToLight() {
    const nopeui::Theme light = nopeui::ThemeForAppsUseLightTheme(1);
    NOPEUI_CHECK(light.background == nopeui::LightTheme().background);
    NOPEUI_CHECK(light.text == nopeui::LightTheme().text);
    NOPEUI_CHECK(light.accent == nopeui::LightTheme().accent);
    return true;
}

// Any non-zero value means light, which is what the registry uses.
bool MapsOtherValuesToLight() {
    const nopeui::Theme light = nopeui::ThemeForAppsUseLightTheme(7);
    NOPEUI_CHECK(light.background == nopeui::LightTheme().background);
    return true;
}

// The public read still returns one of the two base palettes.
bool SystemStillResolves() {
    const nopeui::Theme system = nopeui::SystemTheme();
    const bool is_light = system.background == nopeui::LightTheme().background;
    const bool is_dark = system.background == nopeui::DarkTheme().background;
    NOPEUI_CHECK(is_light || is_dark);
    return true;
}

}  // namespace

int main() {
    if (!MapsZeroToDark()) {
        return 1;
    }
    if (!MapsOneToLight()) {
        return 1;
    }
    if (!MapsOtherValuesToLight()) {
        return 1;
    }
    if (!SystemStillResolves()) {
        return 1;
    }
    return 0;
}
