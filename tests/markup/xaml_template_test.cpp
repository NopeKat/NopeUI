// Covers the control template unit: the shapes a template rejects, the
// attributes it ignores, and the element tree it builds for one target type.

#include "../test_check.h"

#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/content_presenter.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/element.h"
#include "nopeui/markup/xaml.h"

namespace {

bool Contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

bool ExpectFailure(std::wstring_view source, std::string_view expected) {
    auto result = nopeui::xaml::Load(source);
    if (result.ok()) {
        std::fprintf(stderr, "expected \"%s\" but the load succeeded\n",
            std::string(expected).c_str());
        return false;
    }
    if (!Contains(result.error().message, expected)) {
        std::fprintf(stderr, "expected \"%s\" in \"%s\"\n",
            std::string(expected).c_str(), result.error().message.c_str());
        return false;
    }
    return true;
}

// Wraps one template body in the resource block of a stack panel.
std::wstring Template(std::wstring_view body) {
    return std::wstring(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\" "
        L"xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>") +
        std::wstring(body) +
        L"</StackPanel.Resources></StackPanel>";
}

// A template element may carry namespace and structural attributes without
// them being read as control properties.
bool VisualRootIgnoresStructuralAttributes() {
    auto result = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <ControlTemplate x:Key="chrome" TargetType="Button">
      <Border xmlns:local="https://nopeui.local/xaml" x:Name="probe"
              Background="#112233" CornerRadius="4">
        <ContentPresenter/>
      </Border>
    </ControlTemplate>
    <Style x:Key="chromeStyle" TargetType="Button">
      <Setter Property="Template" Value="{StaticResource chrome}"/>
    </Style>
  </StackPanel.Resources>
  <Button x:Name="target" x:Key="chromeStyle" Text="Templated"/>
</StackPanel>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* target = dynamic_cast<nopeui::Button*>(page.Find(L"target"));
    NOPEUI_CHECK(target != nullptr);
    auto* root = dynamic_cast<nopeui::Border*>(target->TemplateRoot());
    NOPEUI_CHECK(root != nullptr);

    nopeui::PropertyValue background;
    NOPEUI_CHECK(root->GetProperty(L"Background", &background));
    std::uint32_t color = 0;
    NOPEUI_CHECK(background.AsColor(&color));
    NOPEUI_CHECK(color == 0x112233u);

    std::vector<nopeui::Element*> children;
    nopeui::Element* root_element = root;
    root_element->CollectChildren(children);
    NOPEUI_CHECK(children.size() == 1);
    NOPEUI_CHECK(dynamic_cast<nopeui::ContentPresenter*>(children[0]) != nullptr);
    return true;
}

// Property elements, unknown attributes and unsupported attributes are all
// refused with the documented text.
bool TemplateRejectsProperties() {
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border.Resources/></ControlTemplate>"),
        "unsupported property element in ControlTemplate"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border><Border.Child/></Border></ControlTemplate>"),
        "property elements are not supported in ControlTemplate"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border Bogus=\"1\"/></ControlTemplate>"),
        "unknown property"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border Click=\"Go\"/></ControlTemplate>"),
        "attribute is not supported in ControlTemplate"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border>stray text</Border></ControlTemplate>"),
        "element does not accept text content"));
    return true;
}

// Template bindings need a known target, a known source and matching types.
bool TemplateRejectsBindings() {
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border Bogus=\"{TemplateBinding Background}\"/>"
                 L"</ControlTemplate>"),
        "TemplateBinding target property is unknown"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border Width=\"{TemplateBinding Nope}\"/></ControlTemplate>"),
        "TemplateBinding source property is unknown"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border Width=\"{TemplateBinding Text}\"/></ControlTemplate>"),
        "TemplateBinding property types differ"));
    return true;
}

// Children follow the container each root type supports.
bool TemplateChildren() {
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<ContentPresenter><Label/></ContentPresenter>"
                 L"</ControlTemplate>"),
        "ContentPresenter does not accept child elements"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Border><Label/><Label/></Border></ControlTemplate>"),
        "template container accepts one child"));
    NOPEUI_CHECK(ExpectFailure(
        Template(L"<ControlTemplate x:Key=\"t\" TargetType=\"Button\">"
                 L"<Button><Label/></Button></ControlTemplate>"),
        "element does not accept child elements in ControlTemplate"));

    // A panel takes any number of children, and each child is built as a
    // control rather than copied from the source tree.
    auto result = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <ControlTemplate x:Key="row" TargetType="Button">
      <StackPanel>
        <Label Text="Left"/>
        <ContentPresenter/>
      </StackPanel>
    </ControlTemplate>
    <Style x:Key="rowStyle" TargetType="Button">
      <Setter Property="Template" Value="{StaticResource row}"/>
    </Style>
  </StackPanel.Resources>
  <Button x:Name="target" x:Key="rowStyle" Text="Right"/>
</StackPanel>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* target = dynamic_cast<nopeui::Button*>(page.Find(L"target"));
    NOPEUI_CHECK(target != nullptr);
    auto* panel = dynamic_cast<nopeui::StackPanel*>(target->TemplateRoot());
    NOPEUI_CHECK(panel != nullptr);

    std::vector<nopeui::Element*> children;
    nopeui::Element* panel_element = panel;
    panel_element->CollectChildren(children);
    NOPEUI_CHECK(children.size() == 2);
    auto* label = dynamic_cast<nopeui::Label*>(children[0]);
    NOPEUI_CHECK(label != nullptr);
    auto* presenter = dynamic_cast<nopeui::ContentPresenter*>(children[1]);
    NOPEUI_CHECK(presenter != nullptr);
    NOPEUI_CHECK(presenter->Text() == L"Right");
    return true;
}

}  // namespace

int main() {
    if (!VisualRootIgnoresStructuralAttributes()) {
        return 1;
    }
    if (!TemplateRejectsProperties()) {
        return 1;
    }
    if (!TemplateRejectsBindings()) {
        return 1;
    }
    if (!TemplateChildren()) {
        return 1;
    }
    return 0;
}
