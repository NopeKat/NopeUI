#ifndef NOPEUI_LAYOUT_PROPERTY_STORE_H_
#define NOPEUI_LAYOUT_PROPERTY_STORE_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/base/event.h"
#include "nopeui/layout/property_trigger.h"
#include "nopeui/properties/property_value.h"

namespace nopeui {

class Element;
struct AttachedPropertyMetadata;

// Holds the value layers of one element: local values, style values, trigger
// values, attached values, and the triggers that write them. The element keeps
// the layout inputs and forwards the property API here, so the layering rules
// live in one place instead of the whole visual tree node.
class PropertyStore {
public:
    using ChangedEvent =
        Event<const PropertyMetadata&, const PropertyValue&, const PropertyValue&>;

    explicit PropertyStore(Element* owner) noexcept : owner_(owner) {}

    Subscription Subscribe(ChangedEvent::Handler handler) {
        return changed_.Subscribe(std::move(handler));
    }

    // Setters that change state directly (SetEnabled, SetForeground) report
    // through here so triggers and bindings see the same event as SetProperty.
    void Raise(
        const PropertyMetadata& metadata,
        const PropertyValue& previous,
        const PropertyValue& value) noexcept {
        changed_.Raise(metadata, previous, value);
    }

    bool GetProperty(std::wstring_view name, PropertyValue* value) const noexcept;
    bool SetProperty(std::wstring_view name, const PropertyValue& value) noexcept;
    bool ApplyStyleProperty(std::wstring_view name, const PropertyValue& value) noexcept;
    bool ClearValue(std::wstring_view name) noexcept;
    bool HasLocalProperty(std::wstring_view name) const noexcept;
    PropertyValue StyleOrDefault(std::wstring_view name) const noexcept;

    bool SetAttachedValue(
        const AttachedPropertyMetadata& metadata,
        const PropertyValue& value,
        bool local) noexcept;
    bool GetAttachedProperty(std::wstring_view name, PropertyValue* value) const noexcept;
    const PropertyValue* FindAttachedProperty(
        const AttachedPropertyMetadata& metadata) const noexcept;

    void AddTrigger(const void* owner, const PropertyTrigger& trigger) noexcept;
    void RefreshTriggers() noexcept;
    void RemoveTriggers(const void* owner) noexcept;
    void ClearStyleValues() noexcept;

    void RaiseControlPropertyChange(
        std::wstring_view name,
        const PropertyValue& previous,
        const PropertyValue& value) noexcept;

private:
    struct TriggerEntry {
        const void* owner = nullptr;
        PropertyTrigger trigger;
    };

    struct AttachedEntry {
        const AttachedPropertyMetadata* metadata = nullptr;
        PropertyValue value;
        // A local value is cleared by ClearValue; a style value is not.
        bool local = false;
    };

    bool SetPropertyCore(
        std::wstring_view name,
        const PropertyValue& value,
        bool local) noexcept;
    void ResetToFallback(std::wstring_view name) noexcept;
    void RecordLocalProperty(std::wstring_view name) noexcept;
    void EvaluateTriggeredProperty(std::wstring_view name) noexcept;
    void SetTriggerValue(std::wstring_view name, const PropertyValue& value) noexcept;
    void ClearTriggerValue(std::wstring_view name) noexcept;

    Element* owner_ = nullptr;
    ChangedEvent changed_;
    std::vector<AttachedEntry> attached_;
    std::vector<std::wstring> local_properties_;
    std::vector<TriggerEntry> triggers_;
    std::unordered_map<std::wstring, Subscription> trigger_subscriptions_;
    std::unordered_map<std::wstring, PropertyValue> trigger_values_;
    std::unordered_map<std::wstring, PropertyValue> style_values_;
    bool evaluating_trigger_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_LAYOUT_PROPERTY_STORE_H_
