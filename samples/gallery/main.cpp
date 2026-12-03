#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <wrl/client.h>

#include "nopeui/base/diagnostic.h"
#include "nopeui/base/geometry.h"
#include "nopeui/properties/property_value.h"
#include "nopeui/controls/adaptive_panel.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/canvas.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/combo_box.h"
#include "nopeui/controls/content_dialog.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/flex_panel.h"
#include "nopeui/controls/fluid_grid.h"
#include "nopeui/controls/flyout.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/image.h"
#include "nopeui/controls/info_bar.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/list_box.h"

#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_button.h"
#include "nopeui/controls/toggle_switch.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/image.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/fluid.h"
#include "nopeui/layout/layout_types.h"
#include "nopeui/platform/window.h"
#include "nopeui/theme/theme.h"
#include "platform_text.h"
#include "win32_backend.h"

#include "adaptive_page.h"

namespace {

using namespace nopeui;

// The gallery folds its three-column panel demo into one column and tightens
// the page margins when the window gets narrow.
class GalleryPage final : public samples::AdaptivePage {
public:
    static Ref<GalleryPage> Create() noexcept {
        return Ref<GalleryPage>(new GalleryPage());
    }

    // Shell-wide shortcuts, handled before the focused control sees the key.
    std::function<bool(unsigned int)> on_key;

protected:
    bool OnKeyDown(unsigned int key) noexcept override {
        if (on_key && on_key(key)) {
            return true;
        }
        return Element::OnKeyDown(key);
    }
};

graphics::TextStyle HeadingStyle() {
    graphics::TextStyle style;
    style.size = 16.0f;
    style.bold = true;
    return style;
}

graphics::TextStyle NoteStyle() {
    graphics::TextStyle style;
    style.size = 12.0f;
    style.wrap = true;
    style.line_spacing = 1.4f;
    return style;
}

// Notes are kept together so the shell can rewrite their line height as the
// window widens: dense paragraphs on a narrow page, looser ones on a wide page.
struct NoteEntry {
    Ref<Label> label;
    graphics::TextStyle base;
};

std::vector<NoteEntry>& NoteEntries() {
    static std::vector<NoteEntry> entries;
    return entries;
}

Ref<Label> Note(std::wstring text) {
    graphics::TextStyle style = NoteStyle();
    auto label = Label::Create(std::move(text), style);
    NoteEntries().push_back(NoteEntry{label, style});
    return label;
}

// Card headings follow the same idea one step down the type scale: their size
// flows with the page width instead of sitting at one value.
struct HeadingEntry {
    Ref<Label> label;
    graphics::TextStyle base;
};

std::vector<HeadingEntry>& HeadingEntries() {
    static std::vector<HeadingEntry> entries;
    return entries;
}

Ref<Label> Heading(std::wstring text) {
    graphics::TextStyle style = HeadingStyle();
    auto label = Label::Create(std::move(text), style);
    HeadingEntries().push_back(HeadingEntry{label, style});
    return label;
}

Ref<Border> Card(std::wstring title, Ref<Element> content) {
    auto card = Border::Create();
    card->UseSurfaceBackground(true);
    card->SetCornerRadius(8.0f);
    card->SetPadding(Thickness{16.0f, 14.0f, 16.0f, 14.0f});

    auto stack = StackPanel::Create(10.0f);
    stack->Add(Heading(std::move(title)));
    stack->Add(std::move(content));
    card->SetChild(stack);
    return card;
}

Ref<Element> SectionBasics(std::vector<Ref<TextBox>>* text_boxes) {
    auto column = StackPanel::Create(10.0f);

    auto row = FlexPanel::Create(8.0f);
    row->SetWrap(true);
    auto primary = Button::Create(L"Button");
    primary->SetKey(L"primary");
    row->Add(primary);
    row->Add(Button::Create(L"Secondary"));
    auto toggle = ToggleButton::Create(L"ToggleButton");
    toggle->SetChecked(true);
    row->Add(toggle);
    row->Add(CheckBox::Create(L"CheckBox"));
    auto radio_a = RadioButton::Create(L"Radio A");
    radio_a->SetChecked(true);
    row->Add(radio_a);
    row->Add(RadioButton::Create(L"Radio B"));
    row->Add(ToggleSwitch::Create(L"ToggleSwitch"));
    column->Add(row);

    auto fields = FlexPanel::Create(8.0f);
    fields->SetDirection(FlexDirection::Column);
    auto name_label = Label::Create(L"TextBox");
    name_label->SetMinWidth(90.0f);
    fields->Add(name_label);
    fields->Add(TextBox::Create(L"Type here, Tab moves on"));
    auto long_label = Label::Create(L"TextBox (long text scrolls)");
    long_label->SetMinWidth(90.0f);
    fields->Add(long_label);
    auto long_field = TextBox::Create(
        L"A line long enough that the caret has to scroll the text into view "
        L"while it is edited with the keyboard.");
    fields->Add(long_field);
    if (text_boxes != nullptr) {
        text_boxes->push_back(long_field);
    }
    column->Add(fields);

    auto ranges = FlexPanel::Create(8.0f);
    ranges->SetDirection(FlexDirection::Column);
    ranges->Add(Label::Create(L"Slider 60 / 0 - 100"));
    ranges->Add(Slider::Create(60.0, 0.0, 100.0));
    ranges->Add(Label::Create(L"ProgressBar 0.72"));
    ranges->Add(ProgressBar::Create(0.72f));
    ranges->Add(Label::Create(L"ProgressBar indeterminate"));
    auto busy = ProgressBar::Create(0.0f);
    busy->SetIndeterminate(true);
    ranges->Add(busy);
    column->Add(ranges);

    auto media = FlexPanel::Create(12.0f);
    media->SetDirection(FlexDirection::Column);

    graphics::Image checker;
    checker.width = 32;
    checker.height = 32;
    checker.pixels.resize(32u * 32u);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            const bool dark = ((x / 8) + (y / 8)) % 2 == 0;
            checker.pixels[static_cast<std::size_t>(y) * 32u +
                           static_cast<std::size_t>(x)] = dark ? 0xFF2B2B2Bu : 0xFFD8D8D8u;
        }
    }
    auto picture = Image::Create();
    picture->SetImage(std::move(checker));
    picture->SetDisplaySize(Size{160.0f, 160.0f});
    picture->SetStretch(ImageStretch::Uniform);
    media->Add(picture);
    media->Add(Note(L"Image: checkerboard BGRA, Uniform stretch"));
    column->Add(media);

    ToolTipService::SetToolTip(primary.Get(), L"Primary button tooltip");
    ToolTipService::SetToolTip(toggle.Get(), L"ToggleButton tooltip");

    auto text = Note(
        L"Tab walks every focusable control in visual order; Space and Enter press "
        L"buttons and toggles, arrows move the slider, and Esc closes popups.");
    column->Add(text);
    return column;
}

Ref<Element> SectionPanels(std::vector<Ref<ComboBox>>* combos) {
    auto column = StackPanel::Create(10.0f);

    auto grid = Grid::Create();
    grid->SetColumns({AutoLength(), StarLength(1.0f), StarLength(1.0f)});
    grid->SetRows({AutoLength(), AutoLength()});
    grid->SetColumnSpacing(8.0f);
    grid->SetRowSpacing(8.0f);
    auto place = [](Element& element, int row, int column_index) {
        element.SetAttachedProperty(GridRowProperty(), PropertyValue(row));
        element.SetAttachedProperty(GridColumnProperty(), PropertyValue(column_index));
    };
    auto cell_a = Label::Create(L"Grid cell 0,0");
    place(*cell_a, 0, 0);
    auto cell_b = Label::Create(L"star 1");
    place(*cell_b, 0, 1);
    auto cell_c = Label::Create(L"star 2");
    place(*cell_c, 0, 2);
    auto cell_d = Label::Create(L"row 1 spans the stars");
    place(*cell_d, 1, 1);
    cell_d->SetAttachedProperty(GridColumnSpanProperty(), PropertyValue(2));
    grid->Add(cell_a);
    grid->Add(cell_b);
    grid->Add(cell_c);
    grid->Add(cell_d);
    column->Add(grid);

    // FluidGrid picks its column count from the width, so this card reflows on
    // its own and needs no breakpoint code in the shell.
    auto fluid = FluidGrid::Create();
    // The floor is fluid too: 170 DIP while the card is small, 220 DIP once it
    // is wide, so the tiles get roomier without a breakpoint.
    fluid->SetFluidMinItemWidth(600.0f, 1100.0f, 170.0f, 220.0f);
    fluid->SetColumnSpacing(8.0f);
    fluid->SetRowSpacing(8.0f);
    for (const wchar_t* text : {L"Tile 1", L"Tile 2", L"Tile 3", L"Tile 4", L"Tile 5", L"Tile 6"}) {
        auto tile = Border::Create();
        tile->UseSurfaceBackground(true);
        tile->SetPadding(Thickness{10.0f, 8.0f, 10.0f, 8.0f});
        tile->SetChild(Label::Create(text));
        fluid->Add(tile);
    }
    column->Add(Label::Create(L"FluidGrid: columns from a 170 to 220 DIP floor"));
    // Justification is what the row does with the width the tiles leave over.
    auto justify_row = FlexPanel::Create(8.0f);
    justify_row->SetWrap(true);
    auto justify = ComboBox::Create();
    justify->SetItems({L"Stretch", L"Start", L"Center", L"End", L"SpaceBetween"});
    justify->SetSelectedIndex(0);
    Ref<FluidGrid> fluid_ref = fluid;
    justify->SetOnSelectionChanged([fluid_ref](std::size_t index) {
        static const FluidJustify kModes[] = {
            FluidJustify::Stretch,
            FluidJustify::Start,
            FluidJustify::Center,
            FluidJustify::End,
            FluidJustify::SpaceBetween,
        };
        if (index < std::size(kModes)) {
            fluid_ref->SetJustify(kModes[index]);
        }
    });
    justify_row->Add(Label::Create(L"Justify"));
    justify_row->Add(justify);
    if (combos != nullptr) {
        combos->push_back(justify);
    }
    column->Add(justify_row);
    column->Add(fluid);

    // Column align keeps the tracks but centers each item inside its own, which
    // only shows once the items are narrower than the columns.
    auto tracks = FluidGrid::Create();
    tracks->SetMinItemWidth(120.0f);
    tracks->SetMaxColumns(3);
    tracks->SetJustify(FluidJustify::Start);
    tracks->SetColumnAlign(FluidAlign::Center);
    tracks->SetColumnSpacing(8.0f);
    tracks->SetRowSpacing(0.0f);
    for (const wchar_t* text : {L"Short", L"A wider label", L"Mid"}) {
        auto chip = Border::Create();
        chip->UseSurfaceBackground(true);
        chip->SetPadding(Thickness{10.0f, 4.0f, 10.0f, 4.0f});
        chip->SetChild(Label::Create(text));
        tracks->Add(chip);
    }
    column->Add(Label::Create(
        L"FluidGrid: column align keeps the tracks and centers each item"));
    column->Add(tracks);

    // A container query: this card reads its own width, so it can sit narrow in
    // a wide window and still switch bands.
    auto probe = AdaptivePanel::Create();
    probe->SetBreakpoints(320.0f, 640.0f);
    probe->UseSurfaceBackground(true);
    probe->SetPadding(Thickness{12.0f, 10.0f, 12.0f, 10.0f});
    auto probe_title = Label::Create(L"Container probe");
    auto probe_status = Note(L"size pending");
    auto probe_flow = FlexPanel::Create(8.0f);
    probe_flow->SetWrap(true);
    for (const wchar_t* text : {L"A", L"B", L"C"}) {
        auto chip = Border::Create();
        chip->SetPadding(Thickness{10.0f, 4.0f, 10.0f, 4.0f});
        chip->SetChild(Label::Create(text));
        probe_flow->Add(chip);
    }
    auto probe_stack = StackPanel::Create(8.0f);
    probe_stack->Add(probe_title);
    probe_stack->Add(probe_status);
    probe_stack->Add(probe_flow);
    probe->SetChild(probe_stack);
    // The size handler gets both axes, so the readout shows the pair; the band
    // handler below only needs the width.
    probe->SetSizeLayout([probe_status](float width, float height) {
        probe_status->SetText(
            L"card " + std::to_wstring(static_cast<int>(width + 0.5f)) + L" x " +
            std::to_wstring(static_cast<int>(height + 0.5f)) + L" DIP");
    });
    probe->SetTierLayout([probe_flow](samples::WidthTier width_tier) {
        probe_flow->SetDirection(width_tier == samples::WidthTier::Narrow
            ? FlexDirection::Column
            : FlexDirection::Row);
    });

    auto probe_row = Grid::Create();
    probe_row->SetColumns({StarLength(1.0f), StarLength(2.0f)});
    probe_row->SetRows({AutoLength()});
    probe_row->SetColumnSpacing(8.0f);
    probe_row->Add(probe);
    auto probe_note = Note(
        L"This card sits in a third of the row, so it goes narrow while the "
        L"window stays wide. The chips stack once the card is under 320 DIP, and "
        L"the readout comes from a query that sees both sides of the card.");
    probe_note->SetAttachedProperty(GridColumnProperty(), PropertyValue(1));
    probe_row->Add(probe_note);
    column->Add(probe_row);

    // The same query on the short axis: this strip is wide enough to be Wide in
    // a wide window, but 96 DIP of height sits under the 150 DIP floor and
    // drops it one band. Nothing here asks about the window.
    auto strip = AdaptivePanel::Create();
    strip->SetBreakpoints(320.0f, 640.0f);
    strip->SetHeightBreakpoint(150.0f);
    strip->SetHeight(96.0f);
    strip->UseSurfaceBackground(true);
    strip->SetPadding(Thickness{12.0f, 8.0f, 12.0f, 8.0f});
    auto strip_status = Note(L"strip pending");
    strip->SetChild(strip_status);
    strip->SetSizeLayout([strip, strip_status](float width, float height) {
        const samples::WidthTier band = strip->SizeTier(width, height);
        const wchar_t* name = band == samples::WidthTier::Wide
            ? L"Wide"
            : (band == samples::WidthTier::Medium ? L"Medium" : L"Narrow");
        strip_status->SetText(
            std::to_wstring(static_cast<int>(width + 0.5f)) + L" x " +
            std::to_wstring(static_cast<int>(height + 0.5f)) + L" DIP: " + name);
    });
    column->Add(Label::Create(
        L"AdaptivePanel: a 96 DIP strip drops a band under a 150 DIP height floor"));
    column->Add(strip);

    auto canvas = Canvas::Create();
    canvas->SetHeight(110.0f);
    auto dot_a = Label::Create(L"Canvas at 12, 10");
    dot_a->SetAttachedProperty(CanvasLeftProperty(), PropertyValue(12.0f));
    dot_a->SetAttachedProperty(CanvasTopProperty(), PropertyValue(10.0f));
    auto dot_b = Button::Create(L"Canvas at 40, 55");
    dot_b->SetAttachedProperty(CanvasLeftProperty(), PropertyValue(40.0f));
    dot_b->SetAttachedProperty(CanvasTopProperty(), PropertyValue(55.0f));
    canvas->Add(dot_a);
    canvas->Add(dot_b);
    column->Add(Label::Create(L"Canvas: absolute positions, 110 DIP tall"));
    column->Add(canvas);

    auto dock = DockPanel::Create();
    dock->SetHeight(120.0f);
    dock->SetLastChildFill(true);
    auto dock_item = [](std::wstring text, int edge) {
        auto strip = Border::Create();
        strip->UseSurfaceBackground(true);
        strip->SetPadding(Thickness{10.0f, 6.0f, 10.0f, 6.0f});
        strip->SetChild(Label::Create(std::move(text)));
        strip->SetAttachedProperty(DockProperty(), PropertyValue(edge));
        return strip;
    };
    dock->Add(dock_item(L"Dock Left", 0));
    dock->Add(dock_item(L"Dock Top", 1));
    dock->Add(dock_item(L"Dock Right", 2));
    dock->Add(dock_item(L"Dock Bottom", 3));
    auto fill = Border::Create();
    fill->UseSurfaceBackground(true);
    fill->SetChild(Label::Create(L"LastChildFill"));
    dock->Add(fill);
    column->Add(dock);

    auto flex = FlexPanel::Create(8.0f);
    flex->SetWrap(true);
    for (const wchar_t* text : {L"Flex 1", L"Flex 2", L"Flex 3", L"Flex 4"}) {
        flex->Add(Button::Create(text));
    }
    auto grow = Button::Create(L"FlexGrow 1");
    grow->SetAttachedProperty(FlexGrowProperty(), PropertyValue(1.0f));
    flex->Add(grow);
    column->Add(flex);

    column->Add(Note(
        L"Resize the window: Grid stars and FlexGrow share the slack, FluidGrid "
        L"picks its column count, DockPanel keeps its edges, ScrollViewer grows a "
        L"scrollbar once the cards no longer fit."));
    return column;
}

Ref<Element> SectionNewControls(
    Window* window,
    std::vector<Ref<ComboBox>>* combos,
    std::vector<Ref<ContentDialog>>* dialogs) {
    auto column = StackPanel::Create(10.0f);

    auto row = FlexPanel::Create(8.0f);
    row->SetWrap(true);

    auto combo = ComboBox::Create();
    combo->SetPlaceholder(L"Pick a theme");
    combo->SetItems({L"Light", L"Dark", L"High contrast"});
    combo->SetSelectedIndex(0);
    auto choice = Note(L"Selected: Light");
    Ref<Label> choice_ref = choice;
    combo->SetOnSelectionChanged([window, choice_ref](std::size_t index) {
        static const wchar_t* kNames[] = {L"Light", L"Dark", L"High contrast"};
        if (index < 3) {
            choice_ref->SetText(std::wstring(L"Selected: ") + kNames[index]);
        }
        if (index == 0) {
            window->SetTheme(LightTheme());
        } else if (index == 1) {
            window->SetTheme(DarkTheme());
        } else if (index == 2) {
            window->SetTheme(HighContrastTheme());
        }
    });
    row->Add(combo);
    row->Add(choice);
    if (combos != nullptr) {
        combos->push_back(combo);
    }

    auto menu_button = Button::Create(L"Open menu");
    auto menu = ContextMenu::Create();
    menu->AddItem(L"Rename", [] {});
    menu->AddItem(L"Duplicate", [] {});
    menu->AddSeparator();
    menu->AddToggleItem(L"Word wrap", true, [choice_ref](bool checked) {
        choice_ref->SetText(checked ? L"Word wrap on" : L"Word wrap off");
    });
    menu->AddToggleItem(L"Show grid", false, [](bool) {});
    Ref<ContextMenu> menu_ref = menu;
    menu_button->SetOnClick([menu_ref, menu_button] {
        menu_ref->ShowAt(*menu_button);
    });
    row->Add(menu_button);

    auto dialog_button = Button::Create(L"Show dialog");
    auto dialog = ContentDialog::Create();
    dialog->SetTitle(L"Apply the new theme?");
    dialog->SetMessage(
        L"The window keeps the picker selection. This dialog is modal: the scrim "
        L"takes the clicks and Escape reports Close.");
    dialog->SetPrimaryButtonText(L"Apply");
    dialog->SetSecondaryButtonText(L"Don't apply");
    dialog->SetCloseButtonText(L"Cancel");
    dialog->SetOnResult([choice_ref, window](ContentDialogResult result) {
        if (result == ContentDialogResult::Primary) {
            window->SetTheme(DarkTheme());
            choice_ref->SetText(L"Selected: Dark");
        }
    });
    Ref<ContentDialog> dialog_ref = dialog;
    dialog_button->SetOnClick([dialog_ref, dialog_button] {
        dialog_ref->Show(*dialog_button);
    });
    row->Add(dialog_button);
    column->Add(row);
    if (dialogs != nullptr) {
        dialogs->push_back(dialog);
    }

    auto info = InfoBar::Create();
    info->SetSeverity(InfoBarSeverity::Warning);
    info->SetTitle(L"Storage is almost full");
    info->SetMessage(L"Free up space before the next capture.");
    info->SetOnClose([choice_ref] {
        choice_ref->SetText(L"Warning dismissed");
    });
    column->Add(info);

    auto error = InfoBar::Create();
    error->SetSeverity(InfoBarSeverity::Error);
    error->SetTitle(L"Publish failed");
    error->SetMessage(L"The release tag already exists on the remote.");
    error->SetIsClosable(false);
    column->Add(error);

    column->Add(Note(
        L"The combo box opens a checked menu in the popup layer, the menu flyout "
        L"keeps its toggle state, and the dialog fills the window so the scrim "
        L"never light-dismisses it."));
    return column;
}

Ref<Element> SectionPopups(Window* window) {
    auto column = StackPanel::Create(10.0f);
    auto row = FlexPanel::Create(8.0f);
    row->SetWrap(true);

    auto hint = Button::Create(L"Hover for tooltip");
    ToolTipService::SetToolTip(hint.Get(), L"ToolTipService shows this after 600 ms");
    row->Add(hint);

    auto flyout = Flyout::Create();
    auto flyout_body = Border::Create();
    flyout_body->UseSurfaceBackground(true);
    flyout_body->SetCornerRadius(8.0f);
    flyout_body->SetPadding(Thickness{16.0f, 12.0f, 16.0f, 12.0f});
    auto flyout_stack = StackPanel::Create(6.0f);
    flyout_stack->Add(Label::Create(L"Flyout content", HeadingStyle()));
    flyout_stack->Add(Note(L"Esc or an outside click closes it."));
    flyout_body->SetChild(flyout_stack);
    flyout->SetContent(flyout_body);

    auto open_flyout = Button::Create(L"Open flyout");
    Ref<Element> flyout_ref = flyout;
    open_flyout->SetOnClick([window, flyout_ref] {
        window->ShowPopup(flyout_ref, Point{320.0f, 120.0f});
    });
    row->Add(open_flyout);
    column->Add(row);

    auto menu_host = Border::Create();
    menu_host->UseSurfaceBackground(true);
    menu_host->SetCornerRadius(6.0f);
    menu_host->SetPadding(Thickness{16.0f, 12.0f, 16.0f, 12.0f});
    menu_host->SetChild(Label::Create(L"Right click this card for a ContextMenu"));
    auto menu = ContextMenu::Create();
    menu->AddItem(L"Light theme", [window] { window->SetTheme(LightTheme()); });
    menu->AddItem(L"Dark theme", [window] { window->SetTheme(DarkTheme()); });
    menu->AddItem(L"Contrast theme", [window] { window->SetTheme(HighContrastTheme()); });
    menu_host->SetContextMenu(menu);
    column->Add(menu_host);

    column->Add(Note(
        L"Flyouts, tooltips and context menus live in the window popup layer: the "
        L"drop-down is not part of the content tree, and Escape or an outside click "
        L"closes it."));
    return column;
}

bool g_packet_text = false;

// The win32 packet reuses the DirectWrite run, so this switch changes who
// shapes and paints the text without changing how it looks.
void UseTextStack(bool packet) {
    if (packet) {
        nopeui::abi::UsePlatformText(nopeui::abi::BuiltinWin32Platform());
    } else {
        nopeui::abi::ClearPlatformText();
    }
}

Ref<Element> SectionTheme(Window* window) {
    auto row = FlexPanel::Create(8.0f);
    row->SetWrap(true);
    auto light = Button::Create(L"Light");
    light->SetOnClick([window] { window->SetTheme(LightTheme()); });
    auto dark = Button::Create(L"Dark");
    dark->SetOnClick([window] { window->SetTheme(DarkTheme()); });
    auto contrast = Button::Create(L"Contrast");
    contrast->SetOnClick([window] { window->SetTheme(HighContrastTheme()); });
    auto system = Button::Create(L"System");
    system->SetOnClick([window] { window->SetTheme(SystemTheme()); });
    row->Add(light);
    row->Add(dark);
    row->Add(contrast);
    row->Add(system);

    // A text stack switch: controls shape their runs once and keep them, so the
    // specimen is rewritten to make the new stack shape something right away.
    auto specimen = Label::Create(g_packet_text ? L"Specimen: platform text packet"
                                                : L"Specimen: DirectWrite");
    Ref<Label> specimen_ref = specimen;
    auto text_toggle = ToggleSwitch::Create(L"Platform text stack");
    text_toggle->SetChecked(g_packet_text);
    text_toggle->SetOnCheckedChanged([specimen_ref](bool checked) {
        g_packet_text = checked;
        UseTextStack(checked);
        specimen_ref->SetText(checked ? L"Specimen: platform text packet"
                                      : L"Specimen: DirectWrite");
    });
    row->Add(text_toggle);
    row->Add(specimen);
    return row;
}

enum class PageId {
    Controls,
    Panels,
    Popups,
    Settings,
};

struct NavEntry {
    PageId id;
    const wchar_t* title;
    // Segoe Fluent Icons glyph, the same column NavigationViewItem draws.
    const wchar_t* glyph;
};

const NavEntry kSamplePages[] = {
    {PageId::Controls, L"Controls", L"\uE71D"},
    {PageId::Panels, L"Layout panels", L"\uE8A9"},
    {PageId::Popups, L"Popups", L"\uE8A7"},
};

const NavEntry kAppPages[] = {
    {PageId::Settings, L"Settings", L"\uE713"},
};

std::wstring Fold(std::wstring_view text) {
    std::wstring folded(text);
    std::transform(folded.begin(), folded.end(), folded.begin(), [](wchar_t character) {
        return static_cast<wchar_t>(std::towlower(character));
    });
    return folded;
}

graphics::TextStyle PageTitleStyle() {
    graphics::TextStyle style;
    style.size = 22.0f;
    style.bold = true;
    return style;
}

graphics::TextStyle GroupLabelStyle() {
    graphics::TextStyle style;
    style.size = 11.0f;
    style.bold = true;
    return style;
}

// A NavigationView group header: the caption on the leading edge and a chevron
// on the trailing one. Pressing it folds the list underneath, the way the group
// headers of a NavigationView do.
class NavGroupHeader : public Element {
public:
    static Ref<NavGroupHeader> Create(std::wstring text) noexcept {
        Ref<NavGroupHeader> header(new NavGroupHeader());
        header->chevron_style_.size = kChevronSize;
        header->chevron_style_.font_family = L"Segoe Fluent Icons";
        header->SetText(std::move(text));
        header->UpdateChevron();
        return header;
    }

    void SetText(std::wstring text) noexcept {
        text_ = std::move(text);
        text_run_.reset();
        if (!text_.empty()) {
            graphics::TextStyle style;
            style.size = 14.0f;
            style.bold = true;
            auto created = graphics::TextRun::Create(text_, style);
            if (created.ok()) {
                text_run_ = std::move(created.value());
            }
        }
        InvalidateLayout();
    }

    const std::wstring& Text() const noexcept {
        return text_;
    }

    bool IsExpanded() const noexcept {
        return expanded_;
    }

    void SetExpanded(bool expanded) noexcept {
        if (expanded_ == expanded) {
            return;
        }
        expanded_ = expanded;
        UpdateChevron();
        Invalidate();
    }

    void SetOnToggle(std::function<void(bool)> handler) {
        on_toggle_ = std::move(handler);
    }

    // Flips the group and reports it, so a pointer press and a keyboard or test
    // driven toggle share one path.
    void Toggle() noexcept {
        expanded_ = !expanded_;
        UpdateChevron();
        Invalidate();
        if (on_toggle_) {
            on_toggle_(expanded_);
        }
    }

    std::wstring_view TypeName() const noexcept override {
        return L"NavGroupHeader";
    }

protected:
    Size MeasureOverride(Size available) noexcept override {
        return Size{available.width, (std::min)(kHeight, available.height)};
    }

    void PaintContent(ID2D1RenderTarget* target) noexcept override {
        const Theme& colors = Colors();
        if (hovered_) {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> fill;
            if (SUCCEEDED(target->CreateSolidColorBrush(
                    D2D1::ColorF(colors.button_hover),
                    fill.GetAddressOf()))) {
                target->FillRectangle(
                    D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
                    fill.Get());
            }
        }
        if (text_run_ != nullptr) {
            const Size text = text_run_->Measure();
            text_run_->Draw(
                target,
                Point{bounds_.x + kTextLeft, bounds_.y + (bounds_.height - text.height) / 2.0f},
                colors.text);
        }
        if (chevron_run_ != nullptr) {
            const Size arrow = chevron_run_->Measure();
            chevron_run_->Draw(
                target,
                Point{
                    bounds_.Right() - kTextLeft - arrow.width,
                    bounds_.y + (bounds_.height - arrow.height) / 2.0f},
                colors.text_secondary);
        }
    }

    void OnPointerEnter() noexcept override {
        hovered_ = true;
        Invalidate();
    }

    void OnPointerLeave() noexcept override {
        hovered_ = false;
        pressed_ = false;
        Invalidate();
    }

    void OnPointerDown(Point) noexcept override {
        pressed_ = true;
    }

    void OnPointerUp(Point point) noexcept override {
        const bool activate = pressed_ && Contains(point);
        pressed_ = false;
        Invalidate();
        if (activate) {
            Toggle();
        }
    }

    bool IsFocusable() const noexcept override {
        return true;
    }

    void CollectFocusable(std::vector<Element*>&) noexcept override {
        // The header takes focus from a click only; Tab stops stay on the lists.
    }

private:
    NavGroupHeader() noexcept = default;

    void UpdateChevron() noexcept {
        chevron_run_.reset();
        const std::wstring glyph = expanded_ ? L"\uE70D" : L"\uE76C";
        auto created = graphics::TextRun::Create(glyph, chevron_style_);
        if (created.ok()) {
            chevron_run_ = std::move(created.value());
        }
        Invalidate();
    }

    static constexpr float kHeight = 40.0f;
    static constexpr float kTextLeft = 16.0f;
    static constexpr float kChevronSize = 12.0f;

    std::wstring text_;
    std::unique_ptr<graphics::TextRun> text_run_;
    std::unique_ptr<graphics::TextRun> chevron_run_;
    graphics::TextStyle chevron_style_{};
    std::function<void(bool)> on_toggle_;
    bool expanded_ = true;
    bool hovered_ = false;
    bool pressed_ = false;
};

std::wstring_view TitleOf(PageId id) {
    switch (id) {
        case PageId::Controls:
            return L"Controls";
        case PageId::Panels:
            return L"Layout panels";
        case PageId::Popups:
            return L"Popups and accessibility";
        case PageId::Settings:
            return L"Settings";
    }
    return L"";
}

std::wstring_view ShortTitleOf(PageId id) {
    switch (id) {
        case PageId::Controls:
            return L"Controls";
        case PageId::Panels:
            return L"Layout panels";
        case PageId::Popups:
            return L"Popups";
        case PageId::Settings:
            return L"Settings";
    }
    return L"";
}

constexpr std::size_t kPageCount = 4;

// Width bands the shell lays itself out in. Below the narrow breakpoint the
// pane folds away into the compact nav; below the medium one it shrinks.
constexpr float kNarrowBelowDip = 620.0f;
constexpr float kMediumBelowDip = 1000.0f;

std::size_t PageIndex(PageId id) {
    return static_cast<std::size_t>(id);
}

// Every fluid type step on the page keeps its two ends here: the page title,
// the card heading, the sidebar rows, the dropdown captions and the body line
// height all read from this table instead of repeating numbers per apply pass.
struct FluidType {
    float start = 0.0f;
    float end = 0.0f;

    float At(float width) const {
        return nopeui::FluidValue(width, 520.0f, 1200.0f, start, end);
    }
};

constexpr FluidType kPageTitleType{20.0f, 22.0f};
constexpr FluidType kCardHeadingType{15.0f, 17.0f};
constexpr FluidType kNavRowType{13.0f, 14.0f};
constexpr FluidType kBodyTextType{13.5f, 15.0f};
constexpr FluidType kDialogTitleType{17.0f, 19.0f};
constexpr FluidType kBodyLineSpacing{1.3f, 1.55f};

// The navigation pane has no horizontal padding of its own: the lists run edge
// to edge so their selection plate spans the pane the way NavigationView draws
// it. Everything that is not a list carries kPaneTextMargin instead.
constexpr Thickness kPanePadding{0.0f, 16.0f, 0.0f, 12.0f};
constexpr Thickness kPaneTextMargin{16.0f, 0.0f, 16.0f, 0.0f};

// The page title flows with the content width instead of stepping at the
// breakpoints: 20 DIP at the narrow end, 22 DIP at the wide end, linear between.
graphics::TextStyle TitleStyle(float content_width) {
    graphics::TextStyle style = PageTitleStyle();
    style.size = kPageTitleType.At(content_width);
    style.wrap = content_width < 1000.0f;
    return style;
}

// The shell mirrors the WinUI 3 Gallery: a left navigation pane with a search
// field and grouped pages, and one scrolling page at a time. Every page is
// built once, so a resize only reconfigures the live tree.
struct Shell {
    Window* window = nullptr;
    Ref<GalleryPage> page;
    Ref<Grid> layout;
    Ref<DockPanel> content_panel;
    Ref<FlexPanel> compact_nav;
    Ref<ToggleButton> compact_buttons[kPageCount];
    Ref<StackPanel> nav;
    Ref<Border> pane;
    Ref<ScrollViewer> content;
    Ref<TextBox> search;
    Ref<NavGroupHeader> sample_group;
    Ref<NavGroupHeader> app_group;
    bool sample_open = true;
    bool app_open = true;
    std::vector<Ref<ComboBox>> combos;
    std::vector<Ref<TextBox>> text_boxes;
    std::vector<Ref<ContentDialog>> dialogs;
    Ref<ListBox> sample_list;
    Ref<ListBox> app_list;
    Ref<StackPanel> pages[kPageCount];
    Ref<Label> titles[kPageCount];
    std::vector<PageId> sample_map;
    std::vector<PageId> app_map;
    PageId current = PageId::Controls;
    samples::WidthTier tier = samples::WidthTier::Wide;
    float width_dip = 0.0f;
    float note_line_spacing = 0.0f;
    float heading_size_dip = 0.0f;
    float nav_text_size_dip = 0.0f;
    float pane_width = 240.0f;
    bool updating = false;
    bool built = false;

    void Build();
    Ref<StackPanel> BuildPage(PageId id);
    void ShowPage(PageId id);
    void ApplyWidth(float width);
    void ApplyTier(samples::WidthTier width_tier);
    void RebuildNav();
    void UpdateCompactNav();
    bool HandleKey(unsigned int key);

    void FillGroup(
        const std::vector<NavEntry>& entries,
        std::vector<PageId>& map,
        const Ref<ListBox>& list,
        const Ref<NavGroupHeader>& header,
        bool open,
        const wchar_t* title) {
        const std::wstring query = Fold(search->Text());
        std::vector<std::wstring> items;
        std::vector<std::wstring> icons;
        map.clear();
        for (const NavEntry& entry : entries) {
            std::wstring label = entry.title;
            if (!query.empty() && Fold(label).find(query) == std::wstring::npos) {
                continue;
            }
            items.push_back(std::move(label));
            icons.emplace_back(entry.glyph);
            map.push_back(entry.id);
        }
        list->SetItemIcons(std::move(icons));
        list->SetItems(items);
        list->SetHeight(items.empty()
            ? 1.0f
            : static_cast<float>(items.size()) * list->ItemHeight());
        // An empty group folds away completely, and a collapsed one keeps its
        // header but drops the rows underneath.
        header->SetText(items.empty() ? std::wstring{} : std::wstring(title));
        header->SetVisible(!items.empty());
        header->SetExpanded(open);
        list->SetVisible(!items.empty() && open);
    }
};

std::unique_ptr<Shell> g_shell;

void Shell::Build() {
    page = GalleryPage::Create();
    page->SetBreakpoints(kNarrowBelowDip, kMediumBelowDip);
    page->SetBorderVisible(false);
    page->SetPadding(Thickness{});
    page->UseSurfaceBackground(true);

    auto shell_grid = Grid::Create();
    shell_grid->SetColumns({PixelLength(240.0f), StarLength(1.0f)});
    shell_grid->SetRows({StarLength(1.0f)});
    layout = shell_grid;

    pane = Border::Create();
    pane->UseSurfaceBackground(true);
    pane->SetBorderVisible(false);
    // Lists run edge to edge, so the plate spans the pane; the text rows carry
    // their margin on their own.
    pane->SetPadding(kPanePadding);
    pane->SetWidth(240.0f);

    nav = StackPanel::Create(8.0f);
    auto nav_title = Label::Create(L"NopeUI Gallery", HeadingStyle());
    nav_title->SetMargin(kPaneTextMargin);
    nav->Add(nav_title);

    search = TextBox::Create();
    search->SetPlaceholder(L"Search");
    search->SetHeight(32.0f);
    search->SetMargin(kPaneTextMargin);
    text_boxes.push_back(search);
    search->SetOnTextChanged([this] { RebuildNav(); });
    nav->Add(search);

    sample_group = NavGroupHeader::Create(L"Samples");
    sample_group->SetOnToggle([this](bool open) {
        sample_open = open;
        sample_list->SetVisible(open);
    });
    nav->Add(sample_group);
    sample_list = ListBox::Create();
    sample_list->SetItemHeight(40.0f);
    sample_list->SetAccessibilityName(L"Samples pages");
    sample_list->SetOnSelectionChanged([this](std::size_t index) {
        if (updating || index >= sample_map.size()) {
            return;
        }
        const PageId id = sample_map[index];
        app_list->ClearSelection();
        if (id != current) {
            ShowPage(id);
        }
    });
    nav->Add(sample_list);

    app_group = NavGroupHeader::Create(L"App");
    app_group->SetOnToggle([this](bool open) {
        app_open = open;
        app_list->SetVisible(open);
    });
    nav->Add(app_group);
    app_list = ListBox::Create();
    app_list->SetItemHeight(40.0f);
    app_list->SetAccessibilityName(L"App pages");
    app_list->SetOnSelectionChanged([this](std::size_t index) {
        if (updating || index >= app_map.size()) {
            return;
        }
        const PageId id = app_map[index];
        sample_list->ClearSelection();
        if (id != current) {
            ShowPage(id);
        }
    });
    nav->Add(app_list);

    pane->SetChild(nav);

    content = ScrollViewer::Create();
    content->SetMargin(Thickness{24.0f, 20.0f, 24.0f, 28.0f});

    compact_nav = FlexPanel::Create(8.0f);
    compact_nav->SetWrap(true);
    compact_nav->SetVisible(false);
    compact_nav->SetAttachedProperty(DockProperty(), PropertyValue(1));
    for (const PageId id : {PageId::Controls, PageId::Panels, PageId::Popups, PageId::Settings}) {
        auto jump = ToggleButton::Create(std::wstring(ShortTitleOf(id)));
        const PageId target = id;
        jump->SetOnClick([this, target] { ShowPage(target); });
        compact_buttons[PageIndex(id)] = jump;
        compact_nav->Add(jump);
    }

    content_panel = DockPanel::Create();
    content_panel->SetLastChildFill(true);
    content_panel->SetAttachedProperty(GridColumnProperty(), PropertyValue(1));
    content_panel->Add(compact_nav);
    content_panel->Add(content);

    shell_grid->Add(pane);
    shell_grid->Add(content_panel);
    page->SetChild(shell_grid);

    for (const PageId id : {PageId::Controls, PageId::Panels, PageId::Popups, PageId::Settings}) {
        BuildPage(id);
    }
    RebuildNav();
    ShowPage(current);
    built = true;
    page->SetResizeLayout([this](float width) { ApplyWidth(width); });
    page->SetTierLayout([this](samples::WidthTier width_tier) { ApplyTier(width_tier); });
    page->on_key = [this](unsigned int key) { return HandleKey(key); };
}

Ref<StackPanel> Shell::BuildPage(PageId id) {
    auto stack = StackPanel::Create(14.0f);
    auto title = Label::Create(std::wstring(TitleOf(id)), PageTitleStyle());
    titles[PageIndex(id)] = title;
    stack->Add(title);

    switch (id) {
        case PageId::Controls:
            stack->Add(Card(
                L"Drop-down, menu, banner, dialog",
                SectionNewControls(window, &combos, &dialogs)));
            stack->Add(Card(L"Controls", SectionBasics(&text_boxes)));
            break;
        case PageId::Panels:
            stack->Add(Card(L"Layout panels", SectionPanels(&combos)));
            break;
        case PageId::Popups:
            stack->Add(Card(L"Popups and accessibility", SectionPopups(window)));
            break;
        case PageId::Settings:
            stack->Add(Card(L"Theme", SectionTheme(window)));
            stack->Add(Card(
                L"About",
                Note(
                    L"A one-window tour of the NopeUI controls. Pick a page on the "
                    L"left; the theme is applied to the whole window.")));
            break;
    }

    pages[PageIndex(id)] = stack;
    return stack;
}

void Shell::ShowPage(PageId id) {
    current = id;
    content->SetChild(pages[PageIndex(id)]);
    content->SetVerticalOffset(0.0f);
    UpdateCompactNav();
}

void Shell::UpdateCompactNav() {
    for (std::size_t index = 0; index < kPageCount; ++index) {
        if (compact_buttons[index]) {
            compact_buttons[index]->SetChecked(index == PageIndex(current));
        }
    }
}

bool Shell::HandleKey(unsigned int key) {
    const bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && key == 'F') {
        search->RequestFocus();
        return true;
    }
    if (key == VK_ESCAPE && window != nullptr &&
        window->FocusedElement() == search.Get()) {
        if (!search->Text().empty()) {
            search->SetText(std::wstring());
            return true;
        }
    }
    return false;
}

// Fluid part of the layout: runs on every resize, so the page title, the
// content margins, the spacing and the pane width move continuously instead of
// jumping between three sets of numbers.
void Shell::ApplyWidth(float width) {
    width_dip = width;
    const bool narrow = tier == samples::WidthTier::Narrow;
    const float horizontal = nopeui::FluidValue(width, 520.0f, 1200.0f, 14.0f, 24.0f);
    content->SetMargin(Thickness{
        horizontal,
        nopeui::FluidValue(width, 520.0f, 1200.0f, 8.0f, 20.0f),
        horizontal,
        nopeui::FluidValue(width, 520.0f, 1200.0f, 16.0f, 28.0f)});

    const float spacing = nopeui::FluidValue(width, 520.0f, 1200.0f, 10.0f, 14.0f);
    for (std::size_t index = 0; index < kPageCount; ++index) {
        pages[index]->SetSpacing(spacing);
    }

    if (!narrow) {
        pane_width = nopeui::FluidValue(width, 620.0f, 1200.0f, 200.0f, 240.0f);
        layout->SetColumns({PixelLength(pane_width), StarLength(1.0f)});
        pane->SetWidth(pane_width);
        pane->SetPadding(kPanePadding);
    }

    const float content_width = (std::max)(
        120.0f,
        width - (narrow ? 0.0f : pane_width) - horizontal * 2.0f);
    for (std::size_t index = 0; index < kPageCount; ++index) {
        titles[index]->SetTextStyle(TitleStyle(content_width));
    }

    // Body copy keeps its size but its line height is fluid, so paragraphs get
    // airier as the page widens instead of staying at one fixed rhythm.
    const float line_spacing = kBodyLineSpacing.At(width);
    note_line_spacing = line_spacing;
    for (NoteEntry& entry : NoteEntries()) {
        entry.base.line_spacing = line_spacing;
        entry.label->SetTextStyle(entry.base);
    }

    // Card headings follow the page title down one step of the type scale.
    const float heading_size = kCardHeadingType.At(content_width);
    heading_size_dip = heading_size;
    for (HeadingEntry& entry : HeadingEntries()) {
        entry.base.size = heading_size;
        entry.label->SetTextStyle(entry.base);
    }

    // The sidebar rows follow the same scale, one step below the headings. The
    // rows keep their 32 DIP height, only the type flows.
    graphics::TextStyle nav_style;
    nav_style.size = kNavRowType.At(width);
    nav_text_size_dip = nav_style.size;
    if (sample_list) {
        sample_list->SetItemTextStyle(nav_style);
    }
    if (app_list) {
        app_list->SetItemTextStyle(nav_style);
    }
    // Dropdowns follow the same step, so the closed value and the open list
    // share one size.
    for (const Ref<ComboBox>& combo : combos) {
        if (combo) {
            combo->SetTextStyle(nav_style);
        }
    }

    // Fields and dialog copy sit a step below the captions, so their type also
    // reads the table instead of holding one fixed size.
    graphics::TextStyle body_style;
    body_style.size = kBodyTextType.At(width);
    for (const Ref<TextBox>& box : text_boxes) {
        if (box) {
            box->SetTextStyle(body_style);
        }
    }
    graphics::TextStyle dialog_style;
    dialog_style.size = kBodyTextType.At(width);
    dialog_style.wrap = true;
    graphics::TextStyle dialog_title;
    dialog_title.size = kDialogTitleType.At(width);
    dialog_title.bold = true;
    for (const Ref<ContentDialog>& dialog : dialogs) {
        if (dialog) {
            dialog->SetMessageTextStyle(dialog_style);
            dialog->SetTitleTextStyle(dialog_title);
            dialog->SetButtonTextStyle(nav_style);
        }
    }
    // The compact strip shows only in the narrow band, but it follows the same
    // curve so the labels never jump when the pane folds away.
    for (std::size_t index = 0; index < kPageCount; ++index) {
        if (compact_buttons[index]) {
            compact_buttons[index]->SetTextStyle(nav_style);
        }
    }
}

// Structural part: only the tier crossings need to hide the pane, swap in the
// compact nav and reflow the demo grid.
void Shell::ApplyTier(samples::WidthTier width_tier) {
    if (built && width_tier == tier) {
        return;
    }
    tier = width_tier;
    const bool narrow = tier == samples::WidthTier::Narrow;
    if (narrow) {
        pane_width = 0.0f;
        layout->SetColumns({PixelLength(0.0f), StarLength(1.0f)});
        pane->SetWidth(0.0f);
        pane->SetPadding(Thickness{});
    }
    pane->SetVisible(!narrow);
    nav->SetVisible(!narrow);
    // The pane folds away below the narrow breakpoint; a short strip of page
    // buttons keeps navigation reachable.
    compact_nav->SetVisible(narrow);
    ApplyWidth(width_dip > 0.0f ? width_dip : 1000.0f);
}

void Shell::RebuildNav() {
    FillGroup(
        std::vector<NavEntry>(std::begin(kSamplePages), std::end(kSamplePages)),
        sample_map,
        sample_list,
        sample_group,
        sample_open,
        L"Samples");
    FillGroup(
        std::vector<NavEntry>(std::begin(kAppPages), std::end(kAppPages)),
        app_map,
        app_list,
        app_group,
        app_open,
        L"App");

    updating = true;
    bool selected = false;
    for (std::size_t index = 0; index < sample_map.size(); ++index) {
        if (sample_map[index] == current) {
            sample_list->SetSelectedIndex(index);
            selected = true;
            break;
        }
    }
    if (!selected) {
        sample_list->ClearSelection();
    }
    selected = false;
    for (std::size_t index = 0; index < app_map.size(); ++index) {
        if (app_map[index] == current) {
            app_list->SetSelectedIndex(index);
            selected = true;
            break;
        }
    }
    if (!selected) {
        app_list->ClearSelection();
    }
    updating = false;
}

Ref<Element> BuildGallery(Window* window) {
    auto shell = std::make_unique<Shell>();
    shell->window = window;
    shell->Build();
    Ref<GalleryPage> page = shell->page;
    g_shell = std::move(shell);
    return page;
}

}  // namespace

namespace {

int g_self_test_checks = 0;
int g_self_test_failures = 0;

void SelfTestLog(const char* text) {
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
    }
}

void Check(bool condition, const char* message) {
    ++g_self_test_checks;
    if (!condition) {
        ++g_self_test_failures;
        SelfTestLog("gallery self-test: ");
        SelfTestLog(message);
        SelfTestLog("\n");
    }
}

// Headless check of the shell contract: navigation names and roles, page
// switching by keyboard, search filtering, and the narrow layout. Run with
// --self-test; it never creates a window.
int RunGallerySelfTest() {
    Ref<Element> root = BuildGallery(nullptr);
    root->Measure(Size{1500.0f, 900.0f});
    root->Arrange(Rect{0.0f, 0.0f, 1500.0f, 900.0f});
    Shell& shell = *g_shell;
    Element* search_element = shell.search.Get();
    Element* sample_element = shell.sample_list.Get();

    Check(!shell.page->IsNarrow(), "wide window renders the wide layout");
    Check(shell.pane->Width() == 240.0f, "wide layout keeps the 240 DIP pane");
    Check(!shell.compact_nav->IsVisible(), "wide layout hides the compact nav");

    // A group header folds its list and opens it again on the next press.
    Check(shell.sample_group->IsExpanded(), "a group starts folded out");
    shell.sample_group->Toggle();
    Check(!shell.sample_group->IsExpanded(), "a press folds the group header");
    Check(!shell.sample_list->IsVisible(), "a folded group hides its rows");
    shell.sample_group->Toggle();
    Check(shell.sample_group->IsExpanded(), "a second press opens the group");
    Check(shell.sample_list->IsVisible(), "an open group shows its rows");

    // The title flows with the content width instead of stepping at a tier.
    Check(TitleStyle(520.0f).size == 20.0f, "a narrow page title starts at 20 DIP");
    Check(TitleStyle(1200.0f).size == 22.0f, "a wide page title tops out at 22 DIP");
    const float middle_title = TitleStyle(860.0f).size;
    Check(middle_title > 20.0f && middle_title < 22.0f,
          "the page title scales between the two ends");

    // Body copy keeps one size but its line height flows with the width.
    Check(std::fabs(shell.note_line_spacing - 1.55f) < 0.01f,
          "a wide page sets the loose line height");
    // Card headings step down from the title but flow the same way.
    Check(std::fabs(shell.heading_size_dip - 17.0f) < 0.05f,
          "a wide page tops the card heading at 17 DIP");
    Check(std::fabs(shell.nav_text_size_dip - 14.0f) < 0.05f,
          "a wide page tops the sidebar rows at 13.5 DIP");

    Check(search_element->AccessibilityRole() == AccessibleRole::Edit,
          "search exposes the edit role");
    Check(search_element->AccessibilityName() == L"Search",
          "search is named Search");
    Check(sample_element->AccessibilityName() == L"Samples pages",
          "sample list is named Samples pages");
    Check(shell.sample_list->ItemCount() == 3, "three sample pages are listed");
    Element* first = shell.sample_list->ContainerFor(0);
    Check(first != nullptr && first->AccessibilityName() == L"Controls",
          "first sample row is named Controls");
    Check(shell.pages[0]->Parent() == shell.content.Get(),
          "the controls page is shown first");

    Check(sample_element->OnKeyDown(VK_DOWN), "down arrow moves the selection");
    Check(shell.current == PageId::Panels, "down arrow opens the panels page");
    Check(shell.pages[1]->Parent() == shell.content.Get(),
          "the panels page replaced the controls page");
    Check(sample_element->OnKeyDown(VK_HOME), "home moves to the first row");
    Check(shell.current == PageId::Controls, "home returns to the controls page");

    shell.search->SetText(L"pop");
    Check(shell.sample_list->ItemCount() == 1, "search narrows the sample list");
    Check(shell.app_list->ItemCount() == 0, "search hides the app group");
    Check(shell.sample_list->ItemText(0) == L"Popups",
          "the filtered row is Popups");
    shell.search->SetText(L"");
    Check(shell.sample_list->ItemCount() == 3, "clearing the search restores rows");

    root->Measure(Size{820.0f, 900.0f});
    root->Arrange(Rect{0.0f, 0.0f, 820.0f, 900.0f});
    Check(shell.page->Tier() == samples::WidthTier::Medium,
          "an 820 DIP window renders the medium layout");
    Check(shell.pane->IsVisible(), "medium layout keeps the navigation pane");
    Check(shell.pane->Width() >= 200.0f && shell.pane->Width() < 240.0f,
          "medium layout narrows the pane below 240 DIP");
    Check(!shell.compact_nav->IsVisible(), "medium layout hides the compact nav");
    Check(shell.note_line_spacing > 1.3f && shell.note_line_spacing < 1.55f,
          "the line height sits between the two ends in the middle");
    Check(shell.heading_size_dip > 15.0f && shell.heading_size_dip < 17.0f,
          "the card heading scales between the two ends");

    root->Measure(Size{520.0f, 900.0f});
    root->Arrange(Rect{0.0f, 0.0f, 520.0f, 900.0f});
    Check(shell.page->IsNarrow(), "a 520 DIP window renders the narrow layout");
    Check(std::fabs(shell.note_line_spacing - 1.3f) < 0.01f,
          "a narrow page sets the tight line height");
    Check(std::fabs(shell.heading_size_dip - 15.0f) < 0.05f,
          "a narrow page holds the card heading at 15 DIP");
    Check(std::fabs(shell.nav_text_size_dip - 13.0f) < 0.05f,
          "a narrow page holds the sidebar rows at 12.5 DIP");
    Check(shell.compact_nav->IsVisible(), "narrow layout shows the compact nav");
    Check(!shell.pane->IsVisible(), "narrow layout hides the navigation pane");
    Check(static_cast<Element*>(shell.compact_buttons[1].Get())->AccessibilityName() ==
              L"Layout panels",
          "compact nav names its pages");

    std::vector<Element*> narrow_stops;
    root->CollectFocusable(narrow_stops);
    Check(!narrow_stops.empty(), "narrow layout still exposes focus stops");
    Check(narrow_stops[0] == shell.compact_buttons[0].Get(),
          "tab reaches the compact nav first");
    Check(narrow_stops.size() > 3 && narrow_stops[3] == shell.compact_buttons[3].Get(),
          "tab walks the compact nav in page order");
    Check(std::find(narrow_stops.begin(), narrow_stops.end(), shell.search.Get()) ==
              narrow_stops.end(),
          "the folded search box leaves the tab order");
    Check(std::find(narrow_stops.begin(), narrow_stops.end(), shell.sample_list.Get()) ==
              narrow_stops.end(),
          "the folded page list leaves the tab order");
    Check(narrow_stops.size() > 4 && narrow_stops[4]->Parent() != shell.compact_nav.Get(),
          "tab moves from the compact nav into the page");

    shell.ShowPage(PageId::Panels);
    Check(shell.current == PageId::Panels, "compact nav opens a page");
    Check(shell.compact_buttons[1]->IsChecked(),
          "compact nav marks the current page");
    Check(!shell.compact_buttons[0]->IsChecked(),
          "compact nav clears the previous page");
    Check(shell.compact_buttons[1]->IsChecked(),
          "compact nav marks the current page");
    Check(!shell.compact_buttons[0]->IsChecked(),
          "compact nav clears the previous page");

    root->Measure(Size{1500.0f, 900.0f});
    root->Arrange(Rect{0.0f, 0.0f, 1500.0f, 900.0f});
    Check(!shell.page->IsNarrow(), "widening restores the wide layout");
    Check(shell.pane->IsVisible(), "widening shows the navigation pane");
    Check(!shell.compact_nav->IsVisible(), "widening hides the compact nav");

    char summary[128];
    std::snprintf(
        summary,
        sizeof(summary),
        "gallery self-test: %d checks, %d failures\n",
        g_self_test_checks,
        g_self_test_failures);
    SelfTestLog(summary);
    return g_self_test_failures == 0 ? 0 : 1;
}

// Frames the command line asks the bench to draw: `--bench` alone draws the
// default, `--bench 600` draws that many. Zero means no bench.
int BenchFrameCount(std::wstring_view command_line) {
    constexpr int kDefaultFrames = 120;
    const size_t marker = command_line.find(L"--bench");
    if (marker == std::wstring_view::npos) {
        return 0;
    }
    size_t cursor = marker + 7;
    while (cursor < command_line.size() && command_line[cursor] == L' ') {
        ++cursor;
    }
    int frames = 0;
    while (cursor < command_line.size() && command_line[cursor] >= L'0' &&
           command_line[cursor] <= L'9') {
        frames = frames * 10 + static_cast<int>(command_line[cursor] - L'0');
        ++cursor;
    }
    return frames > 0 ? frames : kDefaultFrames;
}

struct FrameBenchResult {
    int frames = 0;
    std::uint64_t rendered = 0;
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
};

double Percentile(const std::vector<double>& sorted, double ratio) {
    if (sorted.empty()) {
        return 0.0;
    }
    const size_t index = static_cast<size_t>(ratio * static_cast<double>(sorted.size() - 1));
    const size_t last = sorted.size() - 1;
    return sorted[index < last ? index : last];
}

// Draws a fixed number of frames and keeps the time each one took, so a change
// in the present path shows up as a number instead of an impression.
FrameBenchResult RunFrameBench(Window& window, int frames) {
    FrameBenchResult result;
    result.frames = frames;
    std::vector<double> samples;
    samples.reserve(static_cast<size_t>(frames));
    const std::uint64_t before = window.FrameCount();
    for (int i = 0; i < frames; ++i) {
        // Keep the message queue empty between frames: a long bench otherwise
        // looks like a hung UI thread to the hang watcher.
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        const auto start = std::chrono::steady_clock::now();
        window.RenderFrame();
        samples.push_back(std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count());
    }
    result.rendered = window.FrameCount() - before;
    std::sort(samples.begin(), samples.end());
    result.p50_ms = Percentile(samples, 0.50);
    result.p95_ms = Percentile(samples, 0.95);
    result.p99_ms = Percentile(samples, 0.99);
    result.max_ms = samples.empty() ? 0.0 : samples.back();
    return result;
}

std::string FormatBench(const FrameBenchResult& bench) {
    char buffer[256]{};
    std::snprintf(
        buffer,
        sizeof(buffer),
        "frame bench: %d frames, rendered %llu, p50 %.3f ms, p95 %.3f ms, p99 %.3f ms, "
        "max %.3f ms",
        bench.frames,
        static_cast<unsigned long long>(bench.rendered),
        bench.p50_ms,
        bench.p95_ms,
        bench.p99_ms,
        bench.max_ms);
    return buffer;
}

void ExportDiagnosticsIfRequested(bool requested) {
    if (!requested) {
        return;
    }
    auto exported = ExportDiagnostics("gallery");
    if (!exported.ok()) {
        LogMessage(LogLevel::Warning, "diagnostics export failed: " + exported.error().message);
    }
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR command_line_ptr, _In_ int) {
    const std::wstring_view command_line =
        command_line_ptr != nullptr ? std::wstring_view(command_line_ptr) : std::wstring_view{};
    if (command_line.find(L"--self-test") != std::wstring_view::npos) {
        return RunGallerySelfTest();
    }

    // `--smoke` runs the self-test and the frame bench in one command, so a
    // build can be checked without a person looking at a window.
    const bool smoke = command_line.find(L"--smoke") != std::wstring_view::npos;
    const bool dump_diagnostics =
        command_line.find(L"--dump-diagnostics") != std::wstring_view::npos;
    const int bench_frames = BenchFrameCount(command_line);
    int self_test_code = 0;
    if (smoke) {
        self_test_code = RunGallerySelfTest();
    }

    // A dropped frame or a failing resize is reported through the log, so the
    // sample keeps one open in %LOCALAPPDATA%\NopeUI\diagnostics.
    nopeui::StartDiagnostics();
    nopeui::LogMessage(nopeui::LogLevel::Info, "gallery starting");

    auto result = Window::Create(1100, 760, u"NopeUI Gallery");
    if (!result.ok()) {
        nopeui::LogMessage(nopeui::LogLevel::Error, result.error().message);
        ExportDiagnosticsIfRequested(dump_diagnostics);
        nopeui::StopDiagnostics();
        return 1;
    }

    auto window = std::move(result).value();
    auto* window_ptr = window.Get();

    window->SetCustomTitleBar(true);
    window->SetContent(BuildGallery(window_ptr));

    if (command_line.find(L"--light") != std::wstring_view::npos) {
        window->SetTheme(LightTheme());
    }
    if (command_line.find(L"--dark") != std::wstring_view::npos) {
        window->SetTheme(DarkTheme());
    }
    if (command_line.find(L"--contrast") != std::wstring_view::npos) {
        window->SetTheme(HighContrastTheme());
    }

    window->Show();

    if (smoke || bench_frames > 0) {
        const auto bench = RunFrameBench(*window_ptr, bench_frames > 0 ? bench_frames : 120);
        nopeui::LogMessage(
            bench.rendered > 0 ? nopeui::LogLevel::Info : nopeui::LogLevel::Error,
            FormatBench(bench));
        ExportDiagnosticsIfRequested(dump_diagnostics);
        nopeui::StopDiagnostics();
        if (self_test_code != 0) {
            return self_test_code;
        }
        return bench.rendered > 0 ? 0 : 1;
    }

    auto loop = RunMessageLoop();
    ExportDiagnosticsIfRequested(dump_diagnostics);
    nopeui::StopDiagnostics();
    if (!loop.ok()) {
        return 1;
    }
    return loop.value();
}

