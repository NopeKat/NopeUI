#ifndef NOPEUI_CONTROLS_VIRTUAL_SCROLL_HOST_H_
#define NOPEUI_CONTROLS_VIRTUAL_SCROLL_HOST_H_

#include "nopeui/base/geometry.h"

namespace nopeui {

// A scrollable child can take its viewport and offset from a ScrollViewer
// instead of owning them. ScrollViewer checks this interface before arranging
// its child: a host keeps the full content height and shifts only the realized
// rows, so the virtualization survives inside the regular scroll shell.
class VirtualScrollHost {
public:
    virtual ~VirtualScrollHost() = default;

    // False means ScrollViewer must own the wheel and the offset.
    virtual bool HandlesOwnScroll() const noexcept = 0;
    virtual void SetExternalViewport(
        Size viewport,
        float offset_x,
        float offset_y) noexcept = 0;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_VIRTUAL_SCROLL_HOST_H_
