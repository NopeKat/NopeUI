#ifndef NOPEUI_CONTROLS_TOGGLE_BUTTON_H_
#define NOPEUI_CONTROLS_TOGGLE_BUTTON_H_

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {
namespace graphics {
class TextRun;
}

// Button that keeps a checked state. Click, Enter or Space toggles it.
class ToggleButton : public Element {
public:
    static Ref<ToggleButton> Create(std::wstring text) noexcept;

    bool IsChecked() const noexcept {
        return checked_;
    }
    void SetChecked(bool checked) noexcept;

    // Raised after a user activation (pointer, Enter/Space, automation)
    // toggles the button. SetChecked does not raise it.
    Subscription SubscribeClick(Event<>::Handler handler) {
        return click_.Subscribe(std::move(handler));
    }
    void SetOnClick(Event<>::Handler handler) {
        click_subscription_.Reset();
        click_subscription_ = click_.Subscribe(std::move(handler));
    }

    void SetOnCheckedChanged(std::function<void(bool)> handler) {
        checked_changed_ = std::move(handler);
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ToggleButton";
    }

    // Type for the caption; the 88x32 minimum keeps the hit target intact.
    void SetTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& TextStyle() const noexcept {
        return text_style_;
    }

    // Replaces the caption of a button that is already in the tree.
    void SetText(std::wstring text) noexcept;
    const std::wstring& Text() const noexcept {
        return text_;
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool IsFocusable() const noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnKeyUp(unsigned int key) noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    bool HasAccessibilityInvoke() const noexcept override;
    bool HasAccessibilityToggle() const noexcept override;
    bool AccessibilityToggleOn() const noexcept override;
    void InvokeAccessibility() noexcept override;
    void ToggleAccessibility() noexcept override;
    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(std::wstring_view name, const PropertyValue& value) noexcept override;

private:
    ToggleButton() noexcept = default;

    void Toggle() noexcept;
    void Activate() noexcept;

    std::wstring text_;
    std::unique_ptr<graphics::TextRun> run_;
    graphics::TextStyle text_style_{};
    std::function<void(bool)> checked_changed_;
    Event<> click_;
    Subscription click_subscription_;
    bool checked_ = false;
    bool hovered_ = false;
    bool pressed_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_TOGGLE_BUTTON_H_
