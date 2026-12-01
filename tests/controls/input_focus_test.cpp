// Input routing regressions at the element-tree level: wheel bubbling, tab
// order collection and focus requests reaching the root handler. No window or
// UI Automation is involved.

#include "../test_check.h"

#include <vector>

#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/element.h"

namespace {

class WheelElement final : public nopeui::Element {
public:
    explicit WheelElement(bool focusable) noexcept : focusable_(focusable) {}

    bool IsFocusable() const noexcept override {
        return focusable_;
    }
    bool OnWheel(int delta) noexcept override {
        wheel_delta_ += delta;
        return true;
    }
    int WheelDelta() const noexcept {
        return wheel_delta_;
    }

protected:
    nopeui::Size MeasureOverride(nopeui::Size available) noexcept override {
        return available;
    }
    void PaintContent(ID2D1RenderTarget*) noexcept override {}

private:
    bool focusable_ = false;
    int wheel_delta_ = 0;
};

}  // namespace

int main() {
    auto panel = nopeui::StackPanel::Create(4.0f);
    nopeui::Ref<WheelElement> first(new WheelElement(true));
    nopeui::Ref<WheelElement> second(new WheelElement(false));
    panel->Add(first);
    panel->Add(second);

    // A wheel event bubbles to the first handler that consumes it.
    NOPEUI_CHECK(first->BubbleWheel(120));
    NOPEUI_CHECK(first->WheelDelta() == 120);
    NOPEUI_CHECK(second->WheelDelta() == 0);

    // Tab order follows visual order and skips disabled subtrees. Call through
    // Element because StackPanel narrows the override to protected.
    nopeui::Element* root = panel.Get();
    std::vector<nopeui::Element*> focusables;
    root->CollectFocusable(focusables);
    NOPEUI_CHECK(focusables.size() == 1);
    NOPEUI_CHECK(focusables[0] == first.Get());
    first->SetEnabled(false);
    focusables.clear();
    root->CollectFocusable(focusables);
    NOPEUI_CHECK(focusables.empty());
    first->SetEnabled(true);

    // A control request reaches the root handler with the exact target.
    nopeui::Element* requested = nullptr;
    panel->SetFocusRequestHandler(
        [&](nopeui::Element* element) { requested = element; });
    second->RequestFocus();
    NOPEUI_CHECK(requested == second.Get());
    first->RequestFocus();
    NOPEUI_CHECK(requested == first.Get());

    return 0;
}
