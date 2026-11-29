#ifndef NOPEUI_MARKUP_XAML_LOADER_H_
#define NOPEUI_MARKUP_XAML_LOADER_H_

#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/base/error.h"
#include "nopeui/base/ref.h"
#include "nopeui/base/result.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/layout/control_template.h"
#include "nopeui/layout/element.h"
#include "nopeui/layout/style.h"
#include "nopeui/markup/xaml.h"
#include "nopeui/properties/property_value.h"

#include "xaml_internal.h"

namespace nopeui::xaml::detail {

struct LocalAttributes {
    Element* element = nullptr;
    const Node* node = nullptr;
};

struct ResourceScope {
    Element* owner = nullptr;
    const Node* block = nullptr;
    ResourceScope* parent = nullptr;
    Ref<StyleSheet> styles;
    std::unordered_map<std::wstring, Ref<ControlTemplate>> templates;
    std::unordered_map<std::wstring, Ref<Style>> styles_by_key;
    std::unordered_map<std::wstring, PropertyValue> values;
};

struct DirectTemplate {
    Element* element = nullptr;
    const Node* node = nullptr;
    std::wstring key;
    ResourceScope* scope = nullptr;
};

struct DirectStyle {
    Element* element = nullptr;
    const Node* node = nullptr;
    std::wstring key;
    ResourceScope* scope = nullptr;
};

// Builds a control tree from one parsed document. The declaration lives
// here so the loader units can share it; the definitions are split by
// topic across the markup sources.
class Loader {
public:
    Loader(const LoadContext& context, const Node& root)
        : context_(context), root_(root){}
    Result<LoadResult> Load();
private:
    Result<LoadResult> Failure();
    bool Fail(const Node& node, std::string message);
    bool FindResourceBlock(const Node& node, const Node** block);
    ResourceScope* CreateScope(
        Element& owner,
        const Node& block,
        ResourceScope* parent);
    Ref<ControlTemplate> FindTemplate(
        ResourceScope* scope,
        std::wstring_view key) const;
    Ref<Style> FindStyle(
        ResourceScope* scope,
        std::wstring_view key) const;
    bool FindResourceValue(
        ResourceScope* scope,
        std::wstring_view key,
        PropertyValue* value) const;
    bool AddValueResource(const Node& node, ResourceScope* scope);
    bool AddTemplate(const Node& node, ResourceScope* scope);
    bool ParsePartAttributes(const Node& node, TemplatePart* part);
    bool AddVisualStates(const Node& node, ControlTemplate* control_template);
    bool AddPart(const Node& node, ControlTemplate* control_template);
    TemplateInstance BuildTemplateInstance(const Node& node, Element* source_probe);
    Ref<Element> BuildTemplateElement(
        const Node& node,
        std::vector<TemplateBinding>* bindings,
        Element* source_probe);
    bool ApplyTemplateProperties(
        Ref<Element>& element,
        const Node& node,
        std::vector<TemplateBinding>* bindings,
        Element* source_probe);
    bool AttachTemplateChildren(
        const Node& node,
        Element& element,
        std::vector<TemplateBinding>* bindings,
        Element* source_probe);
    bool BuildResourceObjects();
    Ref<Element> ProbeFor(std::wstring_view target_type);
    bool BuildStyle(const Node& node, ResourceScope* scope);
    bool AddSetter(
        const Node& node,
        Element& probe,
        Style* style,
        ResourceScope* scope);
    bool AddTrigger(const Node& node, Element& probe, Style* style);
    Ref<Element> BuildElement(const Node& node);
    Ref<Element> BuildElementInternal(const Node& node);
    bool ConsumesText(std::wstring_view tag) const noexcept;
    bool AttachChildren(const Node& node, Element& element);
    bool ApplyGridDefinitions(const Node& node, Element& element, bool columns);
    Ref<Element> CreateControl(const Node& node);
    std::wstring DefaultText(const Node& node) const;
    bool ApplyProperties(Element& element, const Node& node, bool local_only);
    bool ApplyAttribute(
        Element& element,
        const Node& node,
        std::wstring_view tag,
        std::wstring_view name,
        std::wstring_view raw,
        bool local_only);
    bool BindEvent(
        Element& element,
        const Node& node,
        std::wstring_view tag,
        std::wstring_view name,
        std::wstring_view raw);
    void ApplyStyles(Element& element);
    ResourceScope* ScopeFor(Element& element) const noexcept;
    bool BuildMenuItems(const Node& node, Element& element);
    bool BuildMenuBar(const Node& node, Element& element);
    bool AddMenuItem(const Node& node, ContextMenu* menu);
    const LoadContext& context_;
    const Node& root_;
    std::deque<ResourceScope> scopes_;
    ResourceScope* current_scope_ = nullptr;
    std::unordered_map<Element*, ResourceScope*> element_scopes_;
    std::unordered_map<std::wstring, Ref<Element>> probes_;
    std::vector<LocalAttributes> locals_;
    std::vector<DirectTemplate> direct_templates_;
    std::vector<DirectStyle> direct_styles_;
    std::unordered_map<std::wstring, Ref<Element>> names_;
    Error error_{};
};

}  // namespace nopeui::xaml::detail

#endif  // NOPEUI_MARKUP_XAML_LOADER_H_
