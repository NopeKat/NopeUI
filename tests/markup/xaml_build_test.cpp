// Covers the control and menu construction layer of the markup loader: which
// element maps to which control, how child nodes are attached, how attributes
// reach element properties, and every documented rejection.

#include "../test_check.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/content_presenter.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/flyout.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/image.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/toggle_switch.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/layout/attached.h"
#include "nopeui/markup/xaml.h"

namespace {

// The shared check macro returns from an int function; these cases are bool so
// main can order them.
#define BUILD_CHECK(condition)                                          \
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

struct EventRecord {
    std::wstring event;
    std::wstring handler;
    nopeui::Element* sender = nullptr;
    bool boolean = false;
    double number = 0.0;
};

nopeui::xaml::LoadContext RecordingContext(std::vector<EventRecord>* events) {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [events](std::wstring_view name)
        -> nopeui::xaml::EventHandler {
        return [events, handler = std::wstring(name)](
                   const nopeui::xaml::EventArgs& args) {
            EventRecord record;
            record.event = std::wstring(args.event);
            record.handler = std::wstring(args.handler);
            record.sender = args.sender;
            record.boolean = args.boolean;
            record.number = args.number;
            events->push_back(std::move(record));
        };
    };
    return context;
}

bool ExpectFailure(
    std::wstring_view source,
    std::string_view expected,
    const nopeui::xaml::LoadContext& context = {}) {
    auto result = nopeui::xaml::Load(source, context);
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

nopeui::xaml::LoadResult LoadOrReport(std::wstring_view source,
    const nopeui::xaml::LoadContext& context = {}) {
    auto result = nopeui::xaml::Load(source, context);
    if (!result.ok()) {
        std::fprintf(stderr, "load failed: %s\n", result.error().message.c_str());
        return {};
    }
    return std::move(result).value();
}

// Each supported tag becomes the matching control, and the constructor
// arguments the tag accepts are parsed on the way in.
bool CheckControlCreation() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml"
            Spacing="6">
  <RadioButton x:Name="radio" Label="Radio"/>
  <ToggleButton x:Name="toggle" Text="Toggle"/>
  <ToggleSwitch x:Name="switch" Label="Switch"/>
  <ToolTip x:Name="tip">Tip text</ToolTip>
  <ProgressBar x:Name="bar" Value="0.25"/>
  <Slider x:Name="slider" Value="0.5" Minimum="0" Maximum="2"/>
  <ScrollViewer x:Name="scroller"/>
  <Flyout x:Name="flyout"/>
  <Image x:Name="image"/>
  <ContentPresenter x:Name="presenter"/>
</StackPanel>
)XAML");
    BUILD_CHECK(page.root.Get() != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::StackPanel*>(page.root.Get()) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::RadioButton*>(page.Find(L"radio")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ToggleButton*>(page.Find(L"toggle")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ToggleSwitch*>(page.Find(L"switch")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ToolTip*>(page.Find(L"tip")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ScrollViewer*>(page.Find(L"scroller")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::Flyout*>(page.Find(L"flyout")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::Image*>(page.Find(L"image")) != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ContentPresenter*>(page.Find(L"presenter")) != nullptr);

    auto* bar = dynamic_cast<nopeui::ProgressBar*>(page.Find(L"bar"));
    BUILD_CHECK(bar != nullptr);
    BUILD_CHECK(std::fabs(bar->Value() - 0.25f) < 0.001f);

    auto* slider = dynamic_cast<nopeui::Slider*>(page.Find(L"slider"));
    BUILD_CHECK(slider != nullptr);
    BUILD_CHECK(std::fabs(slider->Value() - 0.5) < 0.001);
    return true;
}

// Event attributes reach the control's single-handler slot, and firing the
// control reports the XAML names back through EventArgs.
bool CheckEventBinding() {
    std::vector<EventRecord> events;
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <RadioButton x:Name="radio" Label="Radio" CheckedChanged="Radio_Changed"/>
  <ToggleButton x:Name="toggle" Text="Toggle" CheckedChanged="Toggle_Changed"/>
  <ToggleSwitch x:Name="switch" Label="Switch" CheckedChanged="Switch_Changed"/>
  <Slider x:Name="slider" Value="0.25" ValueChanged="Slider_Changed"/>
</StackPanel>
)XAML", RecordingContext(&events));
    BUILD_CHECK(page.root.Get() != nullptr);

    auto* radio = dynamic_cast<nopeui::RadioButton*>(page.Find(L"radio"));
    auto* toggle = dynamic_cast<nopeui::ToggleButton*>(page.Find(L"toggle"));
    auto* toggle_switch = dynamic_cast<nopeui::ToggleSwitch*>(page.Find(L"switch"));
    auto* slider = dynamic_cast<nopeui::Slider*>(page.Find(L"slider"));
    BUILD_CHECK(radio != nullptr && toggle != nullptr);
    BUILD_CHECK(toggle_switch != nullptr && slider != nullptr);

    radio->SetChecked(true);
    BUILD_CHECK(events.size() == 1);
    BUILD_CHECK(events[0].event == L"CheckedChanged");
    BUILD_CHECK(events[0].handler == L"Radio_Changed");
    BUILD_CHECK(events[0].sender == radio);
    BUILD_CHECK(events[0].boolean);

    toggle->SetChecked(true);
    BUILD_CHECK(events.size() == 2);
    BUILD_CHECK(events[1].sender == toggle);
    BUILD_CHECK(events[1].boolean);

    toggle_switch->SetChecked(true);
    BUILD_CHECK(events.size() == 3);
    BUILD_CHECK(events[2].sender == toggle_switch);
    BUILD_CHECK(events[2].boolean);

    slider->SetValue(0.75);
    BUILD_CHECK(events.size() == 4);
    BUILD_CHECK(events[3].event == L"ValueChanged");
    BUILD_CHECK(events[3].handler == L"Slider_Changed");
    BUILD_CHECK(events[3].sender == slider);
    BUILD_CHECK(std::fabs(events[3].number - 0.75) < 0.001);
    return true;
}

// A missing resolver, an unresolved name and an event the control does not
// have all fail the load with the documented text.
bool CheckEventRejections() {
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" Click=\"Go\"/>",
        "event attribute requires a handler resolver"));

    nopeui::xaml::LoadContext empty;
    empty.resolve_event = [](std::wstring_view) -> nopeui::xaml::EventHandler {
        return {};
    };
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" Click=\"Go\"/>",
        "event handler was not found", empty));

    std::vector<EventRecord> events;
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Click=\"Go\"/>",
        "event is not supported by this element", RecordingContext(&events)));
    return true;
}

// MenuBar only carries data rows; the window builds the popup later.
bool CheckMenuBar() {
    nopeui::xaml::LoadContext context;
    context.resolve_event = [](std::wstring_view) {
        return nopeui::xaml::EventHandler([](const nopeui::xaml::EventArgs&) {});
    };
    const auto page = LoadOrReport(LR"XAML(
<MenuBar xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Menu Title="File">
    <Item Text="New" Click="New_Click"/>
    <Item>Open</Item>
  </Menu>
  <Menu Title="Edit"/>
</MenuBar>
)XAML", context);
    auto* bar = dynamic_cast<nopeui::MenuBar*>(page.root.Get());
    BUILD_CHECK(bar != nullptr);
    BUILD_CHECK(bar->MenuCount() == 2);
    BUILD_CHECK(bar->ActiveMenuIndex() == -1);

    BUILD_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Label/></MenuBar>",
        "MenuBar expects Menu elements"));
    BUILD_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Menu>"
        L"<Item Text=\"A\"/></Menu></MenuBar>",
        "Menu requires Title"));
    BUILD_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Menu Title=\"M\">"
        L"<Label/></Menu></MenuBar>",
        "Menu expects Item elements"));
    BUILD_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Menu Title=\"M\">"
        L"<Item/></Menu></MenuBar>",
        "Menu Item requires Text"));
    BUILD_CHECK(ExpectFailure(
        L"<MenuBar xmlns=\"https://nopeui.local/xaml\"><Menu Title=\"M\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></Menu></MenuBar>",
        "Click requires a handler resolver"));
    return true;
}

// ContextMenu items are additive, and activating one runs the handler with the
// menu as sender.
bool CheckContextMenu() {
    std::vector<EventRecord> events;
    const auto page = LoadOrReport(LR"XAML(
<ContextMenu xmlns="https://nopeui.local/xaml">
  <Item Text="Copy" Click="Copy_Click"/>
  <ContextMenu.Items>
    <Item>Paste</Item>
  </ContextMenu.Items>
</ContextMenu>
)XAML", RecordingContext(&events));
    auto* menu = dynamic_cast<nopeui::ContextMenu*>(page.root.Get());
    BUILD_CHECK(menu != nullptr);

    std::vector<std::wstring> items;
    menu->CollectAccessibleMenuItems(items);
    BUILD_CHECK(items.size() == 2);
    BUILD_CHECK(items[0] == L"Copy");
    BUILD_CHECK(items[1] == L"Paste");

    BUILD_CHECK(menu->InvokeAccessibilityMenuItem(0));
    BUILD_CHECK(events.size() == 1);
    BUILD_CHECK(events[0].event == L"Click");
    BUILD_CHECK(events[0].handler == L"Copy_Click");
    BUILD_CHECK(events[0].sender == menu);
    BUILD_CHECK(!menu->InvokeAccessibilityMenuItem(9));
    BUILD_CHECK(events.size() == 1);

    BUILD_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\"><Label/>"
        L"</ContextMenu>",
        "ContextMenu expects Item elements"));
    BUILD_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\"><Item/>"
        L"</ContextMenu>",
        "ContextMenu Item requires Text"));
    BUILD_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></ContextMenu>",
        "Click requires a handler resolver"));

    nopeui::xaml::LoadContext empty;
    empty.resolve_event = [](std::wstring_view) -> nopeui::xaml::EventHandler {
        return {};
    };
    BUILD_CHECK(ExpectFailure(
        L"<ContextMenu xmlns=\"https://nopeui.local/xaml\">"
        L"<Item Text=\"A\" Click=\"A_Click\"/></ContextMenu>",
        "event handler was not found", empty));

    // The property element form gives a plain element a right-click menu.
    const auto host = LoadOrReport(LR"XAML(
<Border xmlns="https://nopeui.local/xaml">
  <Border.ContextMenu>
    <ContextMenu>
      <Item Text="Rename"/>
    </ContextMenu>
  </Border.ContextMenu>
</Border>
)XAML");
    BUILD_CHECK(host.root.Get() != nullptr);
    BUILD_CHECK(dynamic_cast<nopeui::ContextMenu*>(host.root->GetContextMenu()) != nullptr);
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\">"
        L"<Border.ContextMenu/></Border>",
        "ContextMenu property expects one element"));
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\">"
        L"<Border.ContextMenu><Label/><Label/></Border.ContextMenu></Border>",
        "ContextMenu property expects one element"));

    // A style attribute has to name a resource, and a content property holds
    // exactly one element whose own build can still fail.
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Style=\"\"/>",
        "Style requires a resource key"));
    BUILD_CHECK(ExpectFailure(
        L"<ContentPresenter xmlns=\"https://nopeui.local/xaml\">"
        L"<ContentPresenter.Content><Label/><Label/></ContentPresenter.Content>"
        L"</ContentPresenter>",
        "Content property expects one element"));
    BUILD_CHECK(ExpectFailure(
        L"<ContentPresenter xmlns=\"https://nopeui.local/xaml\">"
        L"<ContentPresenter.Content><Label Style=\"\"/></ContentPresenter.Content>"
        L"</ContentPresenter>",
        "Style requires a resource key"));
    return true;
}

// Attribute handling that does not go through the plain property converter.
bool CheckAttributeConversions() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Label x:Name="left" Dock="Left"/>
  <Label x:Name="top" Dock="Top"/>
  <Label x:Name="right" Dock="Right"/>
  <Label x:Name="bottom" Dock="Bottom"/>
  <FlexPanel x:Name="row" Direction="Row"/>
  <FlexPanel x:Name="column" Direction="Column"/>
  <FlexPanel x:Name="numeric" Direction="1"/>
  <StackPanel x:Name="vertical" Orientation="Vertical"/>
  <StackPanel x:Name="horizontal" Orientation="Horizontal"/>
  <Border x:Name="padded" Padding="4,6,8,10"/>
  <Image x:Name="none" Stretch="None"/>
  <Image x:Name="fill" Stretch="Fill"/>
  <Image x:Name="uniform" Stretch="Uniform"/>
  <Image x:Name="uniform_fill" Stretch="UniformToFill"/>
  <Button x:Name="tipped" ToolTip="Helper"/>
</StackPanel>
)XAML");
    BUILD_CHECK(page.root.Get() != nullptr);

    const wchar_t* docks[] = {L"left", L"top", L"right", L"bottom"};
    for (int expected = 0; expected < 4; ++expected) {
        nopeui::PropertyValue value;
        BUILD_CHECK(page.Find(docks[expected]) != nullptr);
        BUILD_CHECK(page.Find(docks[expected])->GetAttachedProperty(L"Dock", &value));
        int side = -1;
        BUILD_CHECK(value.AsInt(&side));
        BUILD_CHECK(side == expected);
    }

    auto* row = dynamic_cast<nopeui::FlexPanel*>(page.Find(L"row"));
    auto* column = dynamic_cast<nopeui::FlexPanel*>(page.Find(L"column"));
    auto* numeric = dynamic_cast<nopeui::FlexPanel*>(page.Find(L"numeric"));
    BUILD_CHECK(row != nullptr && column != nullptr && numeric != nullptr);
    BUILD_CHECK(row->GetDirection() == nopeui::FlexDirection::Row);
    BUILD_CHECK(column->GetDirection() == nopeui::FlexDirection::Column);
    BUILD_CHECK(numeric->GetDirection() == nopeui::FlexDirection::Column);

    auto* vertical = dynamic_cast<nopeui::StackPanel*>(page.Find(L"vertical"));
    auto* horizontal = dynamic_cast<nopeui::StackPanel*>(page.Find(L"horizontal"));
    BUILD_CHECK(vertical != nullptr && horizontal != nullptr);
    BUILD_CHECK(vertical->GetOrientation() == nopeui::Orientation::Vertical);
    BUILD_CHECK(horizontal->GetOrientation() == nopeui::Orientation::Horizontal);

    // Border keeps its padding private, so the accepted form only has to load.
    BUILD_CHECK(dynamic_cast<nopeui::Border*>(page.Find(L"padded")) != nullptr);

    auto* none = dynamic_cast<nopeui::Image*>(page.Find(L"none"));
    auto* fill = dynamic_cast<nopeui::Image*>(page.Find(L"fill"));
    auto* uniform = dynamic_cast<nopeui::Image*>(page.Find(L"uniform"));
    auto* uniform_fill = dynamic_cast<nopeui::Image*>(page.Find(L"uniform_fill"));
    BUILD_CHECK(none != nullptr && fill != nullptr);
    BUILD_CHECK(uniform != nullptr && uniform_fill != nullptr);
    BUILD_CHECK(none->Stretch() == nopeui::ImageStretch::None);
    BUILD_CHECK(fill->Stretch() == nopeui::ImageStretch::Fill);
    BUILD_CHECK(uniform->Stretch() == nopeui::ImageStretch::Uniform);
    BUILD_CHECK(uniform_fill->Stretch() == nopeui::ImageStretch::UniformToFill);

    BUILD_CHECK(nopeui::ToolTipService::GetToolTip(page.Find(L"tipped")) == L"Helper");
    return true;
}

// Every attribute path has one rejection, and the message names the problem.
bool CheckAttributeRejections() {
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Dock=\"Middle\"/>",
        "invalid Dock value"));
    BUILD_CHECK(ExpectFailure(
        L"<FlexPanel xmlns=\"https://nopeui.local/xaml\" Direction=\"Sideways\"/>",
        "invalid Direction value"));
    BUILD_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\" Orientation=\"Diagonal\"/>",
        "invalid Orientation"));
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\" Padding=\"nope\"/>",
        "invalid Padding"));
    BUILD_CHECK(ExpectFailure(
        L"<Image xmlns=\"https://nopeui.local/xaml\" Stretch=\"Zoom\"/>",
        "invalid Stretch"));
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" xmlns:x=\"https://nopeui.local/xaml\""
        L" Grid.Column=\"abc\"/>",
        "invalid attached property value"));
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Bogus=\"1\"/>",
        "unknown property"));
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" CornerRadius=\"half\"/>",
        "invalid property value"));
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\" Bogus=\"{ThemeResource Accent}\"/>",
        "unknown property"));
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\""
        L" CornerRadius=\"{ThemeResource Accent}\"/>",
        "ThemeResource value does not match the property"));
    return true;
}

// Child attachment rules: which tags take children, and how many.
bool CheckChildRules() {
    BUILD_CHECK(ExpectFailure(
        L"<Label xmlns=\"https://nopeui.local/xaml\"><Label/></Label>",
        "element does not accept child elements"));
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\"><Label/><Label/></Border>",
        "Border accepts one child"));
    BUILD_CHECK(ExpectFailure(
        L"<ScrollViewer xmlns=\"https://nopeui.local/xaml\"><Label/>"
        L"<Label/></ScrollViewer>",
        "ScrollViewer accepts one child"));
    BUILD_CHECK(ExpectFailure(
        L"<Flyout xmlns=\"https://nopeui.local/xaml\"><Label/><Label/></Flyout>",
        "Flyout accepts one child"));
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\"><Border.Content/></Border>",
        "Content property expects one element"));
    BUILD_CHECK(ExpectFailure(
        L"<Border xmlns=\"https://nopeui.local/xaml\"><Border.Content>"
        L"<Label/><Label/></Border.Content></Border>",
        "Content property expects one element"));
    BUILD_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\"><Label.Foo/>"
        L"</StackPanel>",
        "unsupported property element"));
    BUILD_CHECK(ExpectFailure(
        L"<Panel.Foo xmlns=\"https://nopeui.local/xaml\"/>",
        "unsupported property element"));
    BUILD_CHECK(ExpectFailure(
        L"<Grid xmlns=\"https://nopeui.local/xaml\">stray</Grid>",
        "element does not accept text content"));

    const auto one_child = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml">
  <Border><Border.Content><Label Text="in"/></Border.Content></Border>
  <ScrollViewer><Label Text="scrolled"/></ScrollViewer>
  <Flyout><Label Text="flyout"/></Flyout>
</StackPanel>
)XAML");
    BUILD_CHECK(one_child.root.Get() != nullptr);
    return true;
}

bool CheckGridDefinitions() {
    const auto page = LoadOrReport(LR"XAML(
<Grid xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Grid.ColumnDefinitions>
    <ColumnDefinition Width="Auto"/>
    <ColumnDefinition Width="2*"/>
  </Grid.ColumnDefinitions>
  <Grid.RowDefinitions>
    <RowDefinition Height="40"/>
  </Grid.RowDefinitions>
  <Label Text="cell"/>
</Grid>
)XAML");
    BUILD_CHECK(page.root.Get() != nullptr);
    BUILD_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\">"
        L"<Grid.ColumnDefinitions><ColumnDefinition/></Grid.ColumnDefinitions>"
        L"</StackPanel>",
        "grid definitions require a Grid"));
    BUILD_CHECK(ExpectFailure(
        L"<Grid xmlns=\"https://nopeui.local/xaml\"><Grid.ColumnDefinitions>"
        L"<ColumnDefinition Width=\"wide\"/></Grid.ColumnDefinitions></Grid>",
        "invalid grid track size"));
    BUILD_CHECK(ExpectFailure(
        L"<Grid xmlns=\"https://nopeui.local/xaml\"><Grid.ColumnDefinitions>"
        L"<RowDefinition/></Grid.ColumnDefinitions></Grid>",
        "unexpected grid track element"));
    return true;
}

// Names, resources and constructor arguments that only exist at build time.
bool CheckBuildRejections() {
    BUILD_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\""
        L" xmlns:x=\"https://nopeui.local/xaml\">"
        L"<Label x:Name=\"twice\"/><Label x:Name=\"twice\"/></StackPanel>",
        "duplicate Name"));
    BUILD_CHECK(ExpectFailure(
        L"<Nope xmlns=\"https://nopeui.local/xaml\"/>", "unknown element"));
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" Template=\"\"/>",
        "Template requires a resource key"));
    BUILD_CHECK(ExpectFailure(
        L"<Button xmlns=\"https://nopeui.local/xaml\" Style=\"\"/>",
        "Style requires a resource key"));
    BUILD_CHECK(ExpectFailure(
        L"<StackPanel xmlns=\"https://nopeui.local/xaml\" Spacing=\"wide\"/>",
        "invalid Spacing"));
    BUILD_CHECK(ExpectFailure(
        L"<ProgressBar xmlns=\"https://nopeui.local/xaml\" Value=\"high\"/>",
        "invalid ProgressBar Value"));
    BUILD_CHECK(ExpectFailure(
        L"<Slider xmlns=\"https://nopeui.local/xaml\" Value=\"high\"/>",
        "invalid Slider Value"));
    BUILD_CHECK(ExpectFailure(
        L"<Slider xmlns=\"https://nopeui.local/xaml\" Minimum=\"low\"/>",
        "invalid Slider Minimum"));
    BUILD_CHECK(ExpectFailure(
        L"<Slider xmlns=\"https://nopeui.local/xaml\" Maximum=\"high\"/>",
        "invalid Slider Maximum"));
    BUILD_CHECK(ExpectFailure(
        L"<Image xmlns=\"https://nopeui.local/xaml\""
        L" Source=\"C:\\nopeui-missing-asset.png\"/>",
        "image failed to load"));
    return true;
}

// A resource block on a nested element is consumed, not treated as a child.
bool CheckScopedResources() {
    const auto page = LoadOrReport(LR"XAML(
<StackPanel xmlns="https://nopeui.local/xaml" xmlns:x="https://nopeui.local/xaml">
  <Border>
    <Border.Resources>
      <Style x:Key="box" TargetType="Border">
        <Setter Property="CornerRadius" Value="3"/>
      </Style>
    </Border.Resources>
    <Label Text="inside"/>
  </Border>
  <Label x:Name="outside" Text="outside"/>
</StackPanel>
)XAML");
    BUILD_CHECK(page.root.Get() != nullptr);
    BUILD_CHECK(page.Find(L"outside") != nullptr);
    return true;
}

}  // namespace

int main() {
    NOPEUI_CHECK(CheckControlCreation());
    NOPEUI_CHECK(CheckEventBinding());
    NOPEUI_CHECK(CheckEventRejections());
    NOPEUI_CHECK(CheckMenuBar());
    NOPEUI_CHECK(CheckContextMenu());
    NOPEUI_CHECK(CheckAttributeConversions());
    NOPEUI_CHECK(CheckAttributeRejections());
    NOPEUI_CHECK(CheckChildRules());
    NOPEUI_CHECK(CheckGridDefinitions());
    NOPEUI_CHECK(CheckBuildRejections());
    NOPEUI_CHECK(CheckScopedResources());
    return 0;
}
