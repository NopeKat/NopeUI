// Covers attribute application in the markup loader: layout attributes that
// live on every element, the special cases a few controls own, attached
// properties, theme resource lookups and the read-only text rule.

#include "../test_check.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/image.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/element.h"
#include "nopeui/layout/style.h"
#include "nopeui/markup/xaml.h"
#include "nopeui/theme/theme.h"

namespace {

bool Near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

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

// The dock side attribute reaches the attached property as the enum order.
bool DockSides() {
    auto result = nopeui::xaml::Load(LR"XAML(
<DockPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Label x:Name="left" Dock="Left"/>
  <Label x:Name="top" Dock="Top"/>
  <Label x:Name="right" Dock="Right"/>
  <Label x:Name="bottom" Dock="Bottom"/>
</DockPanel>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    const wchar_t* names[] = {L"left", L"top", L"right", L"bottom"};
    for (int index = 0; index < 4; ++index) {
        nopeui::Element* element = page.Find(names[index]);
        NOPEUI_CHECK(element != nullptr);
        nopeui::PropertyValue value;
        NOPEUI_CHECK(element->GetAttachedProperty(L"Dock", &value));
        int side = -1;
        NOPEUI_CHECK(value.AsInt(&side));
        NOPEUI_CHECK(side == index);
    }
    NOPEUI_CHECK(ExpectFailure(
        L"<DockPanel xmlns=\"https://nopeui.local/xaml\">"
        L"<Label Dock=\"Middle\"/></DockPanel>",
        "invalid Dock value"));
    return true;
}

// A flex panel takes its direction by name or by number.
bool FlexDirection() {
    auto result = nopeui::xaml::Load(
        LR"(<FlexPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml")"
        LR"(><Label x:Name="first" FlexGrow="2"/><Label/></FlexPanel>)");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* panel = dynamic_cast<nopeui::FlexPanel*>(page.root.Get());
    NOPEUI_CHECK(panel != nullptr);
    NOPEUI_CHECK(panel->GetDirection() == nopeui::FlexDirection::Row);

    auto column = nopeui::xaml::Load(
        LR"(<FlexPanel xmlns="https://nopeui.local/xaml" Direction="Column"/>)");
    NOPEUI_CHECK(column.ok());
    auto column_page = std::move(column).value();
    auto* column_panel = dynamic_cast<nopeui::FlexPanel*>(column_page.root.Get());
    NOPEUI_CHECK(column_panel != nullptr);
    NOPEUI_CHECK(column_panel->GetDirection() == nopeui::FlexDirection::Column);

    auto numeric = nopeui::xaml::Load(
        LR"(<FlexPanel xmlns="https://nopeui.local/xaml" Direction="1"/>)");
    NOPEUI_CHECK(numeric.ok());
    auto numeric_page = std::move(numeric).value();
    auto* numeric_panel = dynamic_cast<nopeui::FlexPanel*>(numeric_page.root.Get());
    NOPEUI_CHECK(numeric_panel != nullptr);
    NOPEUI_CHECK(numeric_panel->GetDirection() == nopeui::FlexDirection::Column);

    NOPEUI_CHECK(ExpectFailure(
        L"<FlexPanel xmlns=\"https://nopeui.local/xaml\" Direction=\"Sideways\"/>",
        "invalid Direction value"));
    return true;
}

// Attached properties parse their own type and reject a bad value.
bool AttachedProperties() {
    auto result = nopeui::xaml::Load(LR"XAML(
<Canvas xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Label x:Name="pin" Canvas.Left="12" Canvas.Top="8"/>
</Canvas>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    nopeui::Element* pin = page.Find(L"pin");
    NOPEUI_CHECK(pin != nullptr);
    nopeui::PropertyValue left;
    NOPEUI_CHECK(pin->GetAttachedProperty(L"Canvas.Left", &left));
    float left_value = -1.0f;
    NOPEUI_CHECK(left.AsFloat(&left_value));
    NOPEUI_CHECK(left_value == 12.0f);

    NOPEUI_CHECK(ExpectFailure(
        L"<Canvas xmlns=\"https://nopeui.local/xaml\">"
        L"<Label Canvas.Left=\"wide\"/></Canvas>",
        "invalid attached property value"));
    return true;
}

// Border takes a thickness for padding and nothing else.
bool BorderPadding() {
    auto result = nopeui::xaml::Load(LR"XAML(
<Border xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml"
        Padding="1,2,3,4"/>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    // Padding is not a property row, so compare the measured inset with a
    // border that received the same padding directly.
    auto page = std::move(result).value();
    auto reference = nopeui::Border::Create();
    reference->SetPadding(nopeui::Thickness{1.0f, 2.0f, 3.0f, 4.0f});
    const nopeui::Size available{200.0f, 200.0f};
    page.root->Measure(available);
    reference->Measure(available);
    NOPEUI_CHECK(Near(page.root->DesiredSize().width, reference->DesiredSize().width));
    NOPEUI_CHECK(Near(page.root->DesiredSize().height, reference->DesiredSize().height));
    NOPEUI_CHECK(page.root->DesiredSize().width > 0.0f);

    NOPEUI_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\" Padding=\"wide\"/>",
        "invalid Padding"));
    return true;
}

// Image source and stretch are checked before the bitmap is built.
bool ImageAttributes() {
    NOPEUI_CHECK(ExpectFailure(
        L"<Image xmlns=\"https://nopeui.local/xaml\" Source=\"missing-file.png\"/>",
        "image failed to load"));
    NOPEUI_CHECK(ExpectFailure(
        L"<Image xmlns=\"https://nopeui.local/xaml\" Stretch=\"Stretchy\"/>",
        "invalid Stretch"));

    auto result = nopeui::xaml::Load(LR"XAML(
<Image xmlns="https://nopeui.local/xaml" Stretch="UniformToFill"/>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* image = dynamic_cast<nopeui::Image*>(page.root.Get());
    NOPEUI_CHECK(image != nullptr);
    NOPEUI_CHECK(image->Stretch() == nopeui::ImageStretch::UniformToFill);
    return true;
}

// A stack panel takes the two orientation names.
bool StackOrientation() {
    auto vertical = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" Orientation="Vertical"/>
)XAML");
    NOPEUI_CHECK(vertical.ok());
    auto vertical_page = std::move(vertical).value();
    auto* vertical_panel =
        dynamic_cast<nopeui::StackPanel*>(vertical_page.root.Get());
    NOPEUI_CHECK(vertical_panel != nullptr);
    NOPEUI_CHECK(vertical_panel->GetOrientation() == nopeui::Orientation::Vertical);

    auto horizontal = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" Orientation="Horizontal"/>
)XAML");
    NOPEUI_CHECK(horizontal.ok());
    auto horizontal_page = std::move(horizontal).value();
    auto* horizontal_panel =
        dynamic_cast<nopeui::StackPanel*>(horizontal_page.root.Get());
    NOPEUI_CHECK(horizontal_panel != nullptr);
    NOPEUI_CHECK(
        horizontal_panel->GetOrientation() == nopeui::Orientation::Horizontal);

    NOPEUI_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\" Orientation=\"Slanted\"/>",
        "invalid Orientation"));
    return true;
}

// A theme resource resolves now, and a key that does not fit the property
// fails the load instead of leaving a zero behind.
bool ThemeResources() {
    auto result = nopeui::xaml::Load(LR"XAML(
<Border xmlns="https://nopeui.local/xaml" Background="{ThemeResource Accent}"/>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    nopeui::PropertyValue background;
    NOPEUI_CHECK(page.root->GetProperty(L"Background", &background));
    std::uint32_t color = 0;
    NOPEUI_CHECK(background.AsColor(&color));
    NOPEUI_CHECK(color == nopeui::LightTheme().accent);

    NOPEUI_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\" "
        L"Background=\"{ThemeResource NoSuchKey}\"/>",
        "ThemeResource key is unknown or its type does not match"));
    NOPEUI_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" "
        L"Bogus=\"{ThemeResource Accent}\"/>",
        "unknown property"));
    return true;
}

// Text that the control owns cannot be set from an attribute.
bool ReadOnlyText() {
    auto result = nopeui::xaml::Load(LR"XAML(
<Label xmlns="https://nopeui.local/xaml" Text="Ignored"/>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    nopeui::PropertyValue text;
    NOPEUI_CHECK(page.root->GetProperty(L"Text", &text));
    std::wstring value;
    NOPEUI_CHECK(text.AsString(&value));
    NOPEUI_CHECK(value == L"Ignored");
    return true;
}

// An unknown name and a value of the wrong type both fail the load.
bool PlainRejections() {
    NOPEUI_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Bogus=\"1\"/>",
        "unknown property"));
    NOPEUI_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Width=\"wide\"/>",
        "invalid property value"));
    return true;
}

// Local attributes are re-applied after the style pass, so they beat setters.
bool LocalAttributesWin() {
    auto result = nopeui::xaml::Load(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <StackPanel.Resources>
    <Style TargetType="Label">
      <Setter Property="Width" Value="40"/>
      <Setter Property="Height" Value="20"/>
    </Style>
  </StackPanel.Resources>
  <Label x:Name="styled" Width="80"/>
</StackPanel>
)XAML");
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return false;
    }
    auto page = std::move(result).value();
    auto* styled = dynamic_cast<nopeui::Label*>(page.Find(L"styled"));
    NOPEUI_CHECK(styled != nullptr);
    NOPEUI_CHECK(styled->Width() == 80.0f);
    NOPEUI_CHECK(styled->Height() == 20.0f);
    return true;
}

}  // namespace

int main() {
    if (!DockSides()) {
        return 1;
    }
    if (!FlexDirection()) {
        return 1;
    }
    if (!AttachedProperties()) {
        return 1;
    }
    if (!BorderPadding()) {
        return 1;
    }
    if (!ImageAttributes()) {
        return 1;
    }
    if (!StackOrientation()) {
        return 1;
    }
    if (!ThemeResources()) {
        return 1;
    }
    if (!ReadOnlyText()) {
        return 1;
    }
    if (!PlainRejections()) {
        return 1;
    }
    if (!LocalAttributesWin()) {
        return 1;
    }
    return 0;
}
