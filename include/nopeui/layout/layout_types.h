#ifndef NOPEUI_LAYOUT_LAYOUT_TYPES_H_
#define NOPEUI_LAYOUT_LAYOUT_TYPES_H_

namespace nopeui {

// How an element fills the slot its parent hands it. Stretch is the default,
// matching the usual desktop layout rule; an explicit Width or Height turns
// Stretch into the matching non-stretch behavior once the constraint clamps.
enum class HorizontalAlignment {
    Left,
    Center,
    Right,
    Stretch,
};

enum class VerticalAlignment {
    Top,
    Center,
    Bottom,
    Stretch,
};

// Grid track sizing. Pixel lengths are fixed, Auto asks the content, Star
// divides the remaining space by weight. Every track can carry an optional
// minimum and maximum; a zero bound means "no bound". A capped Auto track is
// the fit-content case: content driven, but never wider than the cap.
enum class GridUnitType {
    Pixel,
    Auto,
    Star,
    // A share of the axis the grid is measured against, so the track follows
    // the window instead of a fixed number of DIP.
    Percent,
};

struct GridLength {
    float value = 0.0f;
    GridUnitType unit = GridUnitType::Star;
    // Optional clamp. Zero leaves that side unbounded.
    float min_size = 0.0f;
    float max_size = 0.0f;

    float Weight() const noexcept {
        return value > 0.0f ? value : 1.0f;
    }

    friend bool operator==(const GridLength&, const GridLength&) = default;
};

inline GridLength PixelLength(float value) noexcept {
    return GridLength{value, GridUnitType::Pixel};
}

inline GridLength AutoLength() noexcept {
    return GridLength{0.0f, GridUnitType::Auto};
}

inline GridLength StarLength(float weight = 1.0f) noexcept {
    return GridLength{weight, GridUnitType::Star};
}

// A share of the measured axis: 0.25 is a quarter of it. The share is clamped
// to the 0..1 range, since the tracks could not fit otherwise.
inline GridLength PercentLength(float fraction) noexcept {
    const float value = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
    return GridLength{value, GridUnitType::Percent};
}

inline GridLength MinMaxLength(GridLength track, float min_size, float max_size) noexcept {
    track.min_size = min_size > 0.0f ? min_size : 0.0f;
    track.max_size = max_size > 0.0f ? max_size : 0.0f;
    if (track.max_size > 0.0f && track.min_size > track.max_size) {
        track.min_size = track.max_size;
    }
    return track;
}

// Content sized, capped at limit: the fit-content(limit) track of CSS grid.
inline GridLength FitContentLength(float limit) noexcept {
    GridLength track{0.0f, GridUnitType::Auto};
    track.max_size = limit > 0.0f ? limit : 0.0f;
    return track;
}

// Edge a DockPanel child claims through the attached Dock property. The int
// order is also the markup order used by XAML.
enum class DockSide {
    Left,
    Top,
    Right,
    Bottom,
};

}  // namespace nopeui

#endif  // NOPEUI_LAYOUT_LAYOUT_TYPES_H_
