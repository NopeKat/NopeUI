#ifndef NOPEUI_THEME_THEME_INTERNAL_H_
#define NOPEUI_THEME_THEME_INTERNAL_H_

#include "nopeui/theme/theme.h"

namespace nopeui {

// The palette implied by the AppsUseLightTheme value read from the personalise
// key. Split out from SystemTheme so the mapping can be checked without
// touching the machine setting: zero is dark, anything else is light.
Theme ThemeForAppsUseLightTheme(unsigned long apps_use_light) noexcept;

}  // namespace nopeui

#endif  // NOPEUI_THEME_THEME_INTERNAL_H_
