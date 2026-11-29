// Covers the resource layer of the markup loader: value resources, control
// templates, styles, triggers and the scope chain that hands them down.

#include "../test_check.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/base/strings.h"
#include "nopeui/layout/element.h"
#include "nopeui/markup/xaml.h"

namespace {

#define RESOURCE_CHECK(condition)                                       \
    do {                                                                \
        if (!(condition)) {                                             \
            std::fprintf(stderr, "check failed at %s:%d: %s\n",         \
                __FILE__, __LINE__, #condition);                        \
            return false;                                               \
        }                                                               \
    } while (false)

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

nopeui::xaml::LoadResult LoadOrReport(std::wstring_view source) {
    auto result = nopeui::xaml::Load(source);
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return {};
    }
    return std::move(result).value();
}

float CornerRadiusOf(nopeui::Element* element) {
    nopeui::PropertyValue value;
    if (element == nullptr || !element->GetProperty(L"CornerRadius", &value)) {
        return -1.0f;
    }
    float radius = -1.0f;
    value.AsFloat(&radius);
    return radius;
}

// The four value resource types, read back from the declaring element and from
// a descendant that only sees them through the parent chain.
bool CheckValueResources() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <Color x:Key="accent" Value="#102030"/>
    <Number x:Key="ratio" Value="0.5"/>
    <Thickness x:Key="inset" Value="1,2,3,4"/>
    <String x:Key="title">Hello</String>
    <String x:Key="from_attribute" Value="Attr"/>
  </StackPanel.Resources>
  <Border x:Name="inner">
    <Label Text="child"/>
  </Border>
</StackPanel>
)XAML");
    RESOURCE_CHECK(page.root.Get() != nullptr);
    auto* root = page.root.Get();

    const nopeui::PropertyValue* accent = root->FindLocalResource(L"accent");
    RESOURCE_CHECK(accent != nullptr);
    RESOURCE_CHECK(accent->Type() == nopeui::PropertyValueType::Color);
    std::uint32_t color = 0;
    RESOURCE_CHECK(accent->AsColor(&color));

    const nopeui::PropertyValue* ratio = root->FindLocalResource(L"ratio");
    RESOURCE_CHECK(ratio != nullptr);
    float ratio_value = 0.0f;
    RESOURCE_CHECK(ratio->AsFloat(&ratio_value));
    RESOURCE_CHECK(ratio_value == 0.5f);

    const nopeui::PropertyValue* inset = root->FindLocalResource(L"inset");
    RESOURCE_CHECK(inset != nullptr);
    nopeui::Thickness thickness;
    RESOURCE_CHECK(inset->AsThickness(&thickness));
    RESOURCE_CHECK(thickness.left == 1.0f && thickness.top == 2.0f);
    RESOURCE_CHECK(thickness.right == 3.0f && thickness.bottom == 4.0f);

    const nopeui::PropertyValue* title = root->FindLocalResource(L"title");
    RESOURCE_CHECK(title != nullptr);
    std::wstring text;
    RESOURCE_CHECK(title->AsString(&text));
    RESOURCE_CHECK(text == L"Hello");

    const nopeui::PropertyValue* attr = root->FindLocalResource(L"from_attribute");
    RESOURCE_CHECK(attr != nullptr);
    RESOURCE_CHECK(attr->AsString(&text));
    RESOURCE_CHECK(text == L"Attr");

    // A descendant resolves the same resources through the scope chain.
    auto* inner = page.Find(L"inner");
    RESOURCE_CHECK(inner != nullptr);
    nopeui::PropertyValue found;
    RESOURCE_CHECK(inner->FindResourceValue(L"inset", &found));
    RESOURCE_CHECK(found.AsThickness(&thickness));
    RESOURCE_CHECK(thickness.bottom == 4.0f);
    RESOURCE_CHECK(inner->FindLocalResource(L"inset") == nullptr);
    return true;
}

// A control template can be written as named parts or as a visual tree, and
// both forms reject the shapes they cannot support.
bool CheckControlTemplates() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <ControlTemplate x:Key="parts" TargetType="Button">
      <Part Name="Background" Background="#0067C0" Border="#005A9E"
            CornerRadius="6" Padding="2,4,2,4"/>
      <Part Name="Content" Foreground="#FFFFFF"/>
    </ControlTemplate>
    <ControlTemplate x:Key="states" TargetType="CheckBox">
      <Part Name="Box" Background="#202020"/>
      <VisualStateGroup Name="CommonStates">
        <VisualState Name="Normal">
          <StateSetter Part="Box" Background="#303030"/>
        </VisualState>
      </VisualStateGroup>
    </ControlTemplate>
    <ControlTemplate x:Key="visual" TargetType="Border">
      <Border Background="{TemplateBinding Background}">
        <ContentPresenter/>
      </Border>
    </ControlTemplate>
  </StackPanel.Resources>
  <Button x:Key="parts" Text="parted"/>
  <CheckBox x:Key="states" Label="stateful"/>
  <Border x:Key="visual"/>
</StackPanel>
)XAML");
    RESOURCE_CHECK(page.root.Get() != nullptr);

    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\">"
        L"<StackPanel.Resources><ControlTemplate TargetType=\"Button\">"
        L"<Part Name=\"A\"/></ControlTemplate></StackPanel.Resources></StackPanel>",
        "ControlTemplate requires Key"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"dup\" TargetType=\"Button\"><Part Name=\"A\"/>"
        L"</ControlTemplate><ControlTemplate x:Key=\"dup\" TargetType=\"Button\">"
        L"<Part Name=\"B\"/></ControlTemplate></StackPanel.Resources></StackPanel>",
        "duplicate ControlTemplate Key"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"mix\" TargetType=\"Button\">"
        L"<Part Name=\"A\"/><Border/></ControlTemplate></StackPanel.Resources>"
        L"</StackPanel>",
        "ControlTemplate cannot mix Part and visual content"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"empty\" TargetType=\"Button\"/>"
        L"</StackPanel.Resources></StackPanel>",
        "ControlTemplate requires Part"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"both\" TargetType=\"Button\">"
        L"<Border/><VisualStateGroup Name=\"G\"/>"
        L"</ControlTemplate></StackPanel.Resources></StackPanel>",
        "visual states are only supported on Part templates"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"visual\"><Border/>"
        L"</ControlTemplate></StackPanel.Resources></StackPanel>",
        "visual ControlTemplate requires TargetType"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"two\" TargetType=\"Border\">"
        L"<Border/><Border/></ControlTemplate></StackPanel.Resources></StackPanel>",
        "visual ControlTemplate requires one root element"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"unknown\" TargetType=\"Nope\"><Border/>"
        L"</ControlTemplate></StackPanel.Resources></StackPanel>",
        "unknown element"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"nameless\" TargetType=\"Button\"><Part/>"
        L"</ControlTemplate></StackPanel.Resources></StackPanel>",
        "Part requires Name"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" Background=\"nope\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "invalid Part Background"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" Foreground=\"nope\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "invalid Part Foreground"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" Border=\"nope\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "invalid Part Border"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" CornerRadius=\"wide\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "invalid Part CornerRadius"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" Padding=\"wide\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "invalid Part Padding"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"bad\" TargetType=\"Button\">"
        L"<Part Name=\"A\" Text=\"x\"/></ControlTemplate>"
        L"</StackPanel.Resources></StackPanel>",
        "unknown Part attribute"));
    return true;
}

// Visual states are only valid next to Part templates, and each level names
// what it expects.
bool CheckVisualStateErrors() {
    const wchar_t* prefix =
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"t\" TargetType=\"CheckBox\">"
        L"<Part Name=\"Box\"/>";
    const wchar_t* suffix = L"</ControlTemplate></StackPanel.Resources></StackPanel>";

    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup/>" + suffix,
        "VisualStateGroup requires Name"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup Name=\"G\"><Nope/></VisualStateGroup>" + suffix,
        "VisualStateGroup expects VisualState elements"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup Name=\"G\"><VisualState/></VisualStateGroup>" + suffix,
        "VisualState requires Name"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup Name=\"G\"><VisualState Name=\"S\">"
        L"<Nope/></VisualState></VisualStateGroup>" + suffix,
        "VisualState expects StateSetter elements"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup Name=\"G\"><VisualState Name=\"S\">"
        L"<StateSetter Background=\"#FFFFFF\"/></VisualState></VisualStateGroup>" + suffix,
        "StateSetter requires Part"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<VisualStateGroup Name=\"G\"><VisualState Name=\"S\">"
        L"<StateSetter Part=\"Box\" Background=\"nope\"/></VisualState>"
        L"</VisualStateGroup>" + suffix,
        "invalid Part Background"));
    return true;
}

// The visual form of a template builds a real control tree, so it rejects the
// elements and attributes a template cannot carry.
bool CheckVisualTemplateErrors() {
    const wchar_t* prefix =
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<ControlTemplate x:Key=\"t\" TargetType=\"Border\">";
    const wchar_t* suffix = L"</ControlTemplate></StackPanel.Resources></StackPanel>";

    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border><Border.Content><Label/></Border.Content></Border>" + suffix,
        "property elements are not supported in ControlTemplate"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border><Nope/></Border>" + suffix,
        "unknown element"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border Style=\"x\"/>" + suffix,
        "attribute is not supported in ControlTemplate"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border Click=\"X\"/>" + suffix,
        "attribute is not supported in ControlTemplate"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Grid>stray</Grid>" + suffix,
        "element does not accept text content"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<ContentPresenter><Label/></ContentPresenter>" + suffix,
        "ContentPresenter does not accept child elements"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border><Label/><Label/></Border>" + suffix,
        "template container accepts one child"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Label><Label/></Label>" + suffix,
        "element does not accept child elements in ControlTemplate"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border Bogus=\"{TemplateBinding Background}\"/>" + suffix,
        "TemplateBinding target property is unknown"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border Background=\"{TemplateBinding Bogus}\"/>" + suffix,
        "TemplateBinding source property is unknown"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Border Background=\"{TemplateBinding Width}\"/>" + suffix,
        "TemplateBinding property types differ"));

    // The containers that do take a template child accept it.
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <ControlTemplate x:Key="border_host" TargetType="Border">
      <Border><Label Text="inside"/></Border>
    </ControlTemplate>
    <ControlTemplate x:Key="scroll_host" TargetType="ScrollViewer">
      <ScrollViewer><StackPanel/></ScrollViewer>
    </ControlTemplate>
    <ControlTemplate x:Key="flyout_host" TargetType="Flyout">
      <Flyout><Label Text="tip"/></Flyout>
    </ControlTemplate>
    <ControlTemplate x:Key="panel_host" TargetType="StackPanel">
      <StackPanel><Label Text="one"/><Label Text="two"/></StackPanel>
    </ControlTemplate>
  </StackPanel.Resources>
  <Border x:Key="border_host"/>
</StackPanel>
)XAML");
    RESOURCE_CHECK(page.root.Get() != nullptr);
    return true;
}

// Styles carry setters, templates and triggers, and every level reports what it
// is missing.
bool CheckStylesAndTriggers() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <ControlTemplate x:Key="primary" TargetType="Button">
      <Part Name="Background" Background="#0067C0"/>
    </ControlTemplate>
    <Style TargetType="Button">
      <Setter Property="CornerRadius" Value="5"/>
    </Style>
    <Style x:Key="keyed" TargetType="Button">
      <Setter Property="Template" Value="{StaticResource primary}"/>
      <Trigger Property="CornerRadius" Value="6">
        <Setter Property="Foreground" Value="#112233"/>
      </Trigger>
    </Style>
  </StackPanel.Resources>
  <Button x:Name="plain" Text="plain"/>
  <Button x:Name="keyed" x:Key="keyed" Text="keyed"/>
</StackPanel>
)XAML");
    RESOURCE_CHECK(page.root.Get() != nullptr);
    RESOURCE_CHECK(CornerRadiusOf(page.Find(L"plain")) == 5.0f);
    RESOURCE_CHECK(CornerRadiusOf(page.Find(L"keyed")) == 5.0f);

    const wchar_t* prefix =
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>";
    const wchar_t* suffix = L"</StackPanel.Resources></StackPanel>";

    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style><Setter Property=\"CornerRadius\" Value=\"1\"/>"
        L"</Style>" + suffix,
        "Style requires TargetType"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Nope\"><Setter Property=\"CornerRadius\""
        L" Value=\"1\"/></Style>" + suffix,
        "unknown element"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style x:Key=\"dup\" TargetType=\"Button\"><Setter"
        L" Property=\"CornerRadius\" Value=\"1\"/></Style><Style x:Key=\"dup\""
        L" TargetType=\"Button\"><Setter Property=\"CornerRadius\" Value=\"2\"/>"
        L"</Style>" + suffix,
        "duplicate Style Key"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Setter Value=\"1\"/>"
        L"</Style>" + suffix,
        "Setter requires Property"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Setter Property=\"Bogus\""
        L" Value=\"1\"/></Style>" + suffix,
        "unknown Style property"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Setter"
        L" Property=\"CornerRadius\" Value=\"wide\"/></Style>" + suffix,
        "invalid Style value"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Setter"
        L" Property=\"Template\" Value=\"\"/></Style>" + suffix,
        "Template Setter requires a resource key"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Setter"
        L" Property=\"Template\" Value=\"{StaticResource missing}\"/></Style>" + suffix,
        "Template Setter references an unknown template"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Style TargetType=\"Button\"><Nope/></Style>" + suffix,
        "Style expects Setter or Trigger elements"));
    return true;
}

bool CheckTriggerErrors() {
    const wchar_t* prefix =
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<Style TargetType=\"Button\">";
    const wchar_t* suffix = L"</Style></StackPanel.Resources></StackPanel>";

    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Value=\"1\"><Setter Property=\"CornerRadius\""
        L" Value=\"2\"/></Trigger>" + suffix,
        "Trigger requires Property and Value"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"Bogus\" Value=\"1\"><Setter"
        L" Property=\"CornerRadius\" Value=\"2\"/></Trigger>" + suffix,
        "unknown Trigger property"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"CornerRadius\" Value=\"wide\"><Setter"
        L" Property=\"Foreground\" Value=\"#000000\"/></Trigger>" + suffix,
        "invalid Trigger value"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"CornerRadius\" Value=\"1\"/>" + suffix,
        "Trigger requires Setter elements"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"CornerRadius\" Value=\"1\"><Nope/>"
        L"</Trigger>" + suffix,
        "Trigger expects Setter elements"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"CornerRadius\" Value=\"1\"><Setter"
        L" Property=\"Bogus\" Value=\"2\"/></Trigger>" + suffix,
        "unknown Trigger Setter property"));
    RESOURCE_CHECK(ExpectFailure(
        std::wstring(prefix) + L"<Trigger Property=\"CornerRadius\" Value=\"1\"><Setter"
        L" Property=\"CornerRadius\" Value=\"wide\"/></Trigger>" + suffix,
        "invalid Trigger Setter value"));
    return true;
}

// A resource block can only appear once per element, and each value resource
// needs a key, a value and a value the type accepts.
bool CheckResourceRejections() {
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\">"
        L"<StackPanel.Resources/><Resources/></StackPanel>",
        "element has more than one Resources block"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\">"
        L"<StackPanel.Resources><String Value=\"x\"/></StackPanel.Resources></StackPanel>",
        "resource requires Key"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<String x:Key=\"empty\"/></StackPanel.Resources></StackPanel>",
        "resource requires a value"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<Color x:Key=\"bad\" Value=\"notacolour\"/></StackPanel.Resources>"
        L"</StackPanel>",
        "invalid resource value"));
    RESOURCE_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\"><StackPanel.Resources>"
        L"<Nope x:Key=\"x\" Value=\"1\"/></StackPanel.Resources></StackPanel>",
        "Resources expects Style"));
    return true;
}

// A nested scope beats the outer one for the same key, and the outer value is
// still visible from a sibling that has no scoped override.
bool CheckScopeShadowing() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <String x:Key="title">outer</String>
  </StackPanel.Resources>
  <Border x:Name="scoped">
    <Border.Resources>
      <String x:Key="title">inner</String>
    </Border.Resources>
    <Label Text="scoped"/>
  </Border>
  <Border x:Name="plain"><Label Text="plain"/></Border>
</StackPanel>
)XAML");
    RESOURCE_CHECK(page.root.Get() != nullptr);
    auto* scoped = page.Find(L"scoped");
    auto* plain = page.Find(L"plain");
    RESOURCE_CHECK(scoped != nullptr && plain != nullptr);

    nopeui::PropertyValue value;
    RESOURCE_CHECK(scoped->FindResourceValue(L"title", &value));
    std::wstring text;
    RESOURCE_CHECK(value.AsString(&text));
    RESOURCE_CHECK(text == L"inner");

    RESOURCE_CHECK(plain->FindResourceValue(L"title", &value));
    RESOURCE_CHECK(value.AsString(&text));
    RESOURCE_CHECK(text == L"outer");
    return true;
}

}  // namespace

int main() {
    NOPEUI_CHECK(CheckValueResources());
    NOPEUI_CHECK(CheckControlTemplates());
    NOPEUI_CHECK(CheckVisualStateErrors());
    NOPEUI_CHECK(CheckVisualTemplateErrors());
    NOPEUI_CHECK(CheckStylesAndTriggers());
    NOPEUI_CHECK(CheckTriggerErrors());
    NOPEUI_CHECK(CheckResourceRejections());
    NOPEUI_CHECK(CheckScopeShadowing());
    return 0;
}
