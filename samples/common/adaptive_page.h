#ifndef NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_
#define NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_

#include "nopeui/controls/adaptive_panel.h"

namespace nopeui::samples {

// The pages used to carry their own breakpoint logic. It now lives in the
// library as AdaptivePanel, which reacts to the width of the panel itself, so
// the samples only keep their old names.
using WidthTier = nopeui::WidthTier;
using AdaptivePage = nopeui::AdaptivePanel;

}  // namespace nopeui::samples

#endif  // NOPEUI_SAMPLES_ADAPTIVE_PAGE_H_
