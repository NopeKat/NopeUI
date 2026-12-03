#ifndef NOPEUI_PLATFORM_AUTOMATION_H_
#define NOPEUI_PLATFORM_AUTOMATION_H_

#include <Windows.h>

namespace nopeui {

class Element;

// The narrow window surface the UI Automation providers need. Window
// implements it, so the provider code never includes window.h and the
// provider layer can sit above the window host instead of inside platform.
class AutomationHost {
public:
    virtual ~AutomationHost() = default;

    virtual HWND Handle() const noexcept = 0;
    virtual Element* ContentElement() const noexcept = 0;
    virtual Element* FocusedElement() const noexcept = 0;
    virtual void FocusFromAccessibility(Element* element) noexcept = 0;

    // Reports an action UIA performed on the element, so a host layer can mirror
    // it. Actions are the nopeui_accessible_action values.
    virtual void OnAccessibilityAction(Element* /*element*/,
                                       int /*action*/) noexcept {}
};

// Returns true when the message was an accessibility request and result holds
// the value to hand back to the caller.
bool HandleAutomationGetObject(
    AutomationHost* window,
    HWND hwnd,
    WPARAM wparam,
    LPARAM lparam,
    LRESULT* result) noexcept;

void ReleaseAutomation(AutomationHost* window) noexcept;

// Raises UIA's focus changed event for the element, if a client is listening.
void NotifyAutomationFocus(AutomationHost* window, Element* element) noexcept;

}  // namespace nopeui

#endif  // NOPEUI_PLATFORM_AUTOMATION_H_
