#ifndef NOPEUI_CONTROLS_COMBO_BOX_H_
#define NOPEUI_CONTROLS_COMBO_BOX_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {
namespace graphics {
class TextRun;
}

// Drop-down selector. The list opens in the window popup layer as a checked
// menu, so the control itself stays one element in the layout and shares the
// menu's scrolling and keyboard handling.
class ComboBox : public Element {
public:
    static constexpr std::size_t kNoSelection = static_cast<std::size_t>(-1);

    static Ref<ComboBox> Create() noexcept;

    void SetPlaceholder(std::wstring text) noexcept;
    const std::wstring& Placeholder() const noexcept {
        return placeholder_;
    }

    void SetItems(std::vector<std::wstring> items) noexcept;
    std::size_t ItemCount() const noexcept {
        return items_.size();
    }
    const std::wstring& ItemText(std::size_t index) const noexcept;

    void SetSelectedIndex(std::size_t index) noexcept;
    std::size_t SelectedIndex() const noexcept {
        return selected_;
    }
    const std::wstring& SelectedText() const noexcept;
    void ClearSelection() noexcept {
        SetSelectedIndex(kNoSelection);
    }

    void SetOnSelectionChanged(std::function<void(std::size_t)> handler) noexcept {
        selection_changed_ = std::move(handler);
    }

    bool IsDropDownOpen() const noexcept {
        return open_;
    }
    void OpenDropDown() noexcept;
    void CloseDropDown() noexcept;

    std::wstring_view TypeName() const noexcept override {
        return L"ComboBox";
    }

    // Type for the selected value, the placeholder and every row.
    void SetTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& TextStyle() const noexcept {
        return text_style_;
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool IsFocusable() const noexcept override;
    void OnPopupOpened() noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    bool HasAccessibilityValue() const noexcept override;
    std::wstring AccessibilityValue() const override;
    bool SetAccessibilityValue(std::wstring_view value) override;
    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(std::wstring_view name, const PropertyValue& value) noexcept override;

private:
    ComboBox() noexcept = default;

    void RebuildRuns() noexcept;
    float TextWidth() const noexcept;

    std::wstring placeholder_;
    std::unique_ptr<graphics::TextRun> placeholder_run_;
    graphics::TextStyle text_style_{};
    std::vector<std::wstring> items_;
    std::vector<std::unique_ptr<graphics::TextRun>> runs_;
    std::function<void(std::size_t)> selection_changed_;
    std::size_t selected_ = kNoSelection;
    bool hovered_ = false;
    bool pressed_ = false;
    bool open_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_COMBO_BOX_H_
