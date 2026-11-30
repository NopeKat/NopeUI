#include "nopeui/platform/window.h"

#include "nopeui/a11y/automation.h"

#include "host/overlay_root.h"
#include "window_internal.h"

namespace nopeui {

// Focus: moving it, clearing it, and the hand off from the accessibility
// layer.
void Window::FocusElement(Element* element) noexcept {
    if (focused_ == element) {
        return;
    }
    if (focused_ != nullptr) {
        focused_->SetFocused(false);
    }
    focused_ = element;
    if (focused_ != nullptr) {
        focused_->SetFocused(true);
        Element* node = focused_->Parent();
        while (node != nullptr) {
            node->BringChildIntoView(focused_);
            node = node->Parent();
        }
    }
    NotifyAutomationFocus(this, focused_);
}

void Window::FocusFromAccessibility(Element* element) noexcept {
    if (hwnd_ != nullptr) {
        ::SetFocus(hwnd_);
    }
    FocusElement(element);
    RenderFrame();
}

void Window::MoveFocus(bool forward) noexcept {
    if (!root_) {
        return;
    }
    std::vector<Element*> focusables;
    root_->GatherFocusables(focusables);
    if (focusables.empty()) {
        return;
    }

    std::size_t index = focusables.size();
    for (std::size_t i = 0; i < focusables.size(); ++i) {
        if (focusables[i] == focused_) {
            index = i;
            break;
        }
    }
    std::size_t next = 0;
    if (forward) {
        next = index < focusables.size() ? (index + 1) % focusables.size() : 0;
    } else {
        next = index == 0 ? focusables.size() - 1
                          : (index < focusables.size() ? index - 1 : focusables.size() - 1);
    }
    FocusElement(focusables[next]);
    RenderFrame();
}

void Window::ClearFocus() noexcept {
    if (focused_ == nullptr) {
        return;
    }
    focused_->SetFocused(false);
    focused_ = nullptr;
    RenderFrame();
}

}  // namespace nopeui
