#ifndef NOPEUI_CONTROLS_LIST_BOX_ITEM_H_
#define NOPEUI_CONTROLS_LIST_BOX_ITEM_H_

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"
#include "nopeui/theme/corner_radius.h"

namespace nopeui {

class ListBox;

// One realized row of a ListBox. The container is recycled by the
// virtualization panel, so the owner and index are refreshed on every bind.
class ListBoxItem : public Element {
public:
    static Ref<ListBoxItem> Create(std::wstring text) noexcept;

    void SetText(std::wstring text) noexcept;
    const std::wstring& Text() const noexcept {
        return text_;
    }
    // Optional leading glyph, drawn from the Segoe Fluent Icons family the same
    // way NavigationViewItem draws its Icon. An empty value keeps the row
    // text-only, so existing lists are untouched.
    void SetIcon(std::wstring glyph) noexcept;
    const std::wstring& Icon() const noexcept {
        return icon_;
    }
    // Glyph metrics live in one place so the list can reserve the icon column.
    static float IconSize() noexcept;
    static float IconGap() noexcept;
    // The owner pushes its row type down here on every bind, so a restyle also
    // reaches rows that were recycled rather than recreated.
    void SetTextStyle(graphics::TextStyle style) noexcept;

    void SetOwner(ListBox* owner, std::size_t index) noexcept;
    void SetSelected(bool selected) noexcept;
    bool IsSelected() const noexcept {
        return selected_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ListBoxItem";
    }

    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(
        std::wstring_view name,
        const PropertyValue& value) noexcept override;

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool IsFocusable() const noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool OnKeyUp(unsigned int key) noexcept override;

    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;
    bool HasAccessibilitySelectionItem() const noexcept override;
    bool AccessibilityIsSelected() const noexcept override;
    void SelectAccessibility() noexcept override;
    void AddToAccessibilitySelection() noexcept override;
    void RemoveFromAccessibilitySelection() noexcept override;
    Element* AccessibilitySelectionContainer() noexcept override;

private:
    ListBoxItem() noexcept = default;

    std::wstring text_;
    std::unique_ptr<graphics::TextRun> run_;
    std::wstring icon_;
    std::unique_ptr<graphics::TextRun> icon_run_;
    ListBox* owner_ = nullptr;
    std::size_t index_ = 0;
    float corner_radius_ = corner::kControl;
    // True when the row took focus from a pointer press: WinUI only draws the
    // focus visual for keyboard navigation, so the press path suppresses it.
    bool pointer_focus_ = false;
    bool selected_ = false;
    graphics::TextStyle text_style_{};
    bool hovered_ = false;
    bool pressed_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_LIST_BOX_ITEM_H_
