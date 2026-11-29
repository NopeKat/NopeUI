#ifndef NOPEUI_CONTROLS_SCROLL_VIEWER_INTERNAL_H_
#define NOPEUI_CONTROLS_SCROLL_VIEWER_INTERNAL_H_

namespace nopeui {
namespace detail {

// Layout numbers shared by the measure, paint and input code of ScrollViewer.
inline constexpr float kUnboundedHeight = 1.0e6f;
inline constexpr float kScrollbarWidth = 6.0f;
inline constexpr float kScrollbarHoverWidth = 10.0f;
inline constexpr float kScrollbarHitBand = 14.0f;
inline constexpr float kScrollbarMargin = 3.0f;
inline constexpr float kMinThumbSize = 28.0f;
inline constexpr float kLineHeight = 16.0f;

}  // namespace detail
}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_SCROLL_VIEWER_INTERNAL_H_
