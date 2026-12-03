#ifndef NOPEUI_CONTROLS_BORDER_H_
#define NOPEUI_CONTROLS_BORDER_H_

#include <cstdint>

#include "nopeui/base/geometry.h"
#include "nopeui/properties/property.h"
#include "nopeui/base/ref.h"
#include "nopeui/layout/element.h"

namespace nopeui {

// Draws a background and an optional one pixel outline around a single child.
class Border : public Element {
public:
    static Ref<Border> Create() noexcept;

    void SetChild(Ref<Element> child) noexcept;
    // Removal and ordered insertion keep the layout and the parent links honest.
    bool RemoveChild(Element* child) noexcept override;
    void ClearChildren() noexcept override;
    bool InsertChild(std::size_t index, Ref<Element> child) noexcept override;
    void SetPadding(Thickness padding) noexcept;
    void SetCornerRadius(float radius) noexcept;

    // By default the background follows the theme. UseSurfaceBackground(true)
    // picks the card surface instead of the window background.
    void UseSurfaceBackground(bool surface) noexcept;
    void SetBackground(std::uint32_t color) noexcept;
    void SetBorderColor(std::uint32_t color) noexcept;
    void SetBorderVisible(bool visible) noexcept;

    std::wstring_view TypeName() const noexcept override {
        return L"Border";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    Element* HitTestOverride(Point point) noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    void CollectChildren(std::vector<Element*>& elements) noexcept override;
    const PropertyMetadata* ControlPropertyTable(std::size_t* count) const noexcept override;
    bool GetControlProperty(std::wstring_view name, PropertyValue* value) const noexcept override;
    bool SetControlProperty(std::wstring_view name, const PropertyValue& value) noexcept override;

protected:
    // Subclasses build on the plain background and child slot; Create stays the
    // way to make an unmodified border.
    Border() noexcept = default;

private:
    Ref<Element> child_;
    Thickness padding_;
    Property<std::uint32_t> background_{0};
    Property<std::uint32_t> border_color_{0};
    Property<float> corner_radius_{0.0f};
    bool use_theme_background_ = true;
    bool surface_ = false;
    bool border_visible_ = true;
    bool has_border_color_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_BORDER_H_
