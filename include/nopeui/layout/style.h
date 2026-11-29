#ifndef NOPEUI_LAYOUT_STYLE_H_
#define NOPEUI_LAYOUT_STYLE_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "nopeui/properties/property_value.h"
#include "nopeui/base/ref.h"
#include "nopeui/layout/property_trigger.h"
#include "nopeui/layout/control_template.h"

namespace nopeui {

class Element;

// A style matches by element type name and, optionally, by key. It writes
// metadata-backed properties through Element::SetProperty and may attach a
// control template. Later styles in a sheet win over earlier ones. Triggers
// keep writing while their watched property matches.
class Style : public RefCounted {
public:
    static Ref<Style> Create() noexcept;

    Style& SetTargetType(std::wstring type) noexcept;
    Style& SetTargetKey(std::wstring key) noexcept;
    Style& Set(std::wstring name, PropertyValue value) noexcept;
    Style& SetTemplate(Ref<ControlTemplate> control_template) noexcept;
    Style& AddTrigger(PropertyTrigger trigger) noexcept;

    // Removal entry: a style can be edited after it was applied, so a trigger
    // can be dropped by index. Returns false when the index is out of range.
    bool RemoveTrigger(std::size_t index) noexcept;

    bool Matches(const Element& element) const noexcept;
    void Apply(Element& element) const noexcept;

    const std::vector<PropertyTrigger>& Triggers() const noexcept {
        return triggers_;
    }

private:
    Style() noexcept = default;

    std::wstring target_type_;
    std::wstring target_key_;
    std::unordered_map<std::wstring, PropertyValue> setters_;
    std::vector<PropertyTrigger> triggers_;
    Ref<ControlTemplate> control_template_;
};

class StyleSheet : public RefCounted {
public:
    static Ref<StyleSheet> Create() noexcept;

    void Add(Ref<Style> style) noexcept;

    // Applies matching styles to the element and all descendants.
    void ApplyTo(Element& root) const noexcept;

    const std::vector<Ref<Style>>& Styles() const noexcept {
        return styles_;
    }

private:
    StyleSheet() noexcept = default;

    std::vector<Ref<Style>> styles_;
};

}  // namespace nopeui

#endif  // NOPEUI_LAYOUT_STYLE_H_
