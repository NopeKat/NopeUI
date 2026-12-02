#ifndef NOPEUI_THEME_CORNER_RADIUS_H_
#define NOPEUI_THEME_CORNER_RADIUS_H_

namespace nopeui {

// Corner radii in DIP, matching the WinUI control metrics. Controls read these
// instead of carrying private constants, so one edit moves the whole surface.
namespace corner {

// Buttons, inputs, list items, info bars.
inline constexpr float kControl = 4.0f;

// Flyouts, menus, dialogs, cards and other floating surfaces.
inline constexpr float kOverlay = 8.0f;

// Tooltips sit closer to their anchor and keep the smaller radius.
inline constexpr float kToolTip = 4.0f;

// Title bar surfaces stay square so the caption hugs the frame.
inline constexpr float kCaption = 0.0f;

}  // namespace corner

}  // namespace nopeui

#endif  // NOPEUI_THEME_CORNER_RADIUS_H_
