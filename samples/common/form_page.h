#ifndef NOPEUI_SAMPLES_FORM_PAGE_H_
#define NOPEUI_SAMPLES_FORM_PAGE_H_

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "nopeui/base/geometry.h"
#include "nopeui/properties/property_value.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/check_box.h"
#include "nopeui/controls/dock_panel.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/menu_bar.h"
#include "nopeui/controls/progress_bar.h"
#include "nopeui/controls/radio_button.h"
#include "nopeui/controls/scroll_viewer.h"
#include "nopeui/controls/slider.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/toggle_switch.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/layout_types.h"
#include "nopeui/layout/style.h"
#include "nopeui/layout/control_template.h"

namespace nopeui::samples {

// The form reflows when its page gets narrower than the breakpoint: the label
// column folds above the fields and the grid becomes a single star column.
class FormPage final : public Border {
public:
    static Ref<FormPage> Create() noexcept {
        return Ref<FormPage>(new FormPage());
    }

    void SetNarrowLayout(std::function<void(bool)> handler) {
        narrow_layout_ = std::move(handler);
    }

protected:
    void OnSizeChanged(Size, Size current) noexcept override {
        const bool narrow = current.width < kNarrowBreakpoint;
        if (narrow == narrow_) {
            return;
        }
        narrow_ = narrow;
        if (narrow_layout_) {
            narrow_layout_(narrow);
        }
    }

private:
    static constexpr float kNarrowBreakpoint = 620.0f;

    bool narrow_ = false;
    std::function<void(bool)> narrow_layout_;
};

// One form page shared by the smoke app and the golden tool, so the picture the
// user sees is the picture the baselines pin down. It exists to exercise Grid
// tracks, attached cells, margins, alignment and spanning labels in one tree.
inline Ref<Element> BuildFormPage(std::function<void(bool dark)> on_theme = {}) {
    auto page = FormPage::Create();
    page->SetBorderVisible(false);
    page->SetPadding(Thickness{24.0f, 24.0f, 24.0f, 24.0f});

    auto card = Border::Create();
    card->UseSurfaceBackground(true);
    // The card keeps its content height and the scroller below supplies the
    // empty space, so a tall narrow form can scroll instead of being clipped.
    card->SetVerticalAlignment(VerticalAlignment::Top);
    card->SetCornerRadius(10.0f);
    card->SetPadding(Thickness{28.0f, 24.0f, 28.0f, 24.0f});

    auto grid = Grid::Create();
    grid->SetColumns({AutoLength(), StarLength(1.0f)});
    grid->SetColumnSpacing(16.0f);
    grid->SetRowSpacing(10.0f);
    // Ten auto rows: header, subtitle, four fields, two options, progress and
    // the action bar. Auto keeps the form compact when the window is tall.
    for (int index = 0; index < 10; ++index) {
        grid->AddRow(AutoLength());
    }

    auto place = [](Element& element, int row, int column, int column_span = 1) {
        element.SetAttachedProperty(GridRowProperty(), PropertyValue(row));
        element.SetAttachedProperty(GridColumnProperty(), PropertyValue(column));
        if (column_span > 1) {
            element.SetAttachedProperty(
                GridColumnSpanProperty(), PropertyValue(column_span));
        }
    };

    auto header = Label::Create(L"NopeUI form");
    header->SetMargin(Thickness{0.0f, 0.0f, 0.0f, 4.0f});
    place(*header, 0, 0, 2);
    grid->Add(header);

    auto subtitle = Label::Create(
        L"Grid tracks, margins, alignment and attached cells in one page");
    place(*subtitle, 1, 0, 2);
    grid->Add(subtitle);

    auto field_label = [](const wchar_t* text) {
        auto label = Label::Create(text);
        label->SetMinWidth(96.0f);
        label->SetVerticalAlignment(VerticalAlignment::Center);
        return label;
    };

    auto name_label = field_label(L"Name");
    place(*name_label, 2, 0);
    grid->Add(name_label);
    auto name_box = TextBox::Create(L"Ada Lovelace");
    place(*name_box, 2, 1);
    grid->Add(name_box);

    auto mail_label = field_label(L"Email");
    place(*mail_label, 3, 0);
    grid->Add(mail_label);
    auto mail_box = TextBox::Create(L"ada@example.com");
    place(*mail_box, 3, 1);
    grid->Add(mail_box);

    auto role_label = field_label(L"Role");
    place(*role_label, 4, 0);
    grid->Add(role_label);
    auto roles = StackPanel::Create(18.0f);
    roles->SetOrientation(Orientation::Horizontal);
    auto owner = RadioButton::Create(L"Owner");
    owner->SetChecked(true);
    roles->Add(owner);
    roles->Add(RadioButton::Create(L"Editor"));
    roles->Add(RadioButton::Create(L"Viewer"));
    place(*roles, 4, 1);
    grid->Add(roles);

    auto plan_label = field_label(L"Plan");
    place(*plan_label, 5, 0);
    grid->Add(plan_label);
    auto plans = StackPanel::Create(18.0f);
    plans->SetOrientation(Orientation::Horizontal);
    auto yearly = CheckBox::Create(L"Yearly billing");
    yearly->SetChecked(true);
    plans->Add(yearly);
    auto notify = ToggleSwitch::Create(L"Email updates");
    notify->SetChecked(true);
    plans->Add(notify);
    place(*plans, 5, 1);
    grid->Add(plans);

    auto volume_label = field_label(L"Volume");
    place(*volume_label, 6, 0);
    grid->Add(volume_label);
    auto volume = Slider::Create(60.0, 0.0, 100.0);
    place(*volume, 6, 1);
    grid->Add(volume);

    auto quota_label = field_label(L"Quota");
    place(*quota_label, 7, 0);
    grid->Add(quota_label);
    auto quota = ProgressBar::Create(0.72f);
    place(*quota, 7, 1);
    grid->Add(quota);

    auto hint = Label::Create(
        L"Labels sit in the auto column and keep their width; fields stretch in "
        L"the star column. Everything below is one Grid.");
    hint->SetMargin(Thickness{0.0f, 8.0f, 0.0f, 0.0f});
    place(*hint, 8, 0, 2);
    grid->Add(hint);

    auto actions = StackPanel::Create(10.0f);
    actions->SetOrientation(Orientation::Horizontal);
    auto save = Button::Create(L"Save");
    save->SetKey(L"primary");
    actions->Add(save);
    actions->Add(Button::Create(L"Cancel"));
    if (on_theme) {
        auto light = Button::Create(L"Light");
        light->SetOnClick([on_theme] { on_theme(false); });
        auto dark = Button::Create(L"Dark");
        dark->SetOnClick([on_theme] { on_theme(true); });
        actions->Add(light);
        actions->Add(dark);
    }
    place(*actions, 9, 0, 2);
    grid->Add(actions);

    card->SetChild(grid);

    // The wide layout keeps the label column and folds nothing; below the
    // breakpoint each label moves above its field and the grid widens to the
    // single star column, so the card only scrolls vertically.
    auto apply_profile = [grid, place, header, subtitle, name_label, name_box,
                          mail_label, mail_box, role_label, roles, plan_label,
                          plans, volume_label, volume, quota_label, quota, hint,
                          actions](bool narrow) {
        if (narrow) {
            grid->SetColumns({StarLength(1.0f)});
            grid->SetRows(std::vector<GridLength>(16, AutoLength()));
            // The copy wraps and the option groups stack, so nothing has to
            // run past the single column at the narrowest window.
            graphics::TextStyle wrapping;
            wrapping.wrap = true;
            subtitle->SetTextStyle(wrapping);
            hint->SetTextStyle(wrapping);
            roles->SetOrientation(Orientation::Vertical);
            roles->SetSpacing(6.0f);
            plans->SetOrientation(Orientation::Vertical);
            plans->SetSpacing(6.0f);
            for (Label* label : {name_label.Get(), mail_label.Get(),
                                 role_label.Get(), plan_label.Get(),
                                 volume_label.Get(), quota_label.Get()}) {
                label->SetVerticalAlignment(VerticalAlignment::Bottom);
            }
            place(*header, 0, 0);
            place(*subtitle, 1, 0);
            place(*name_label, 2, 0);
            place(*name_box, 3, 0);
            place(*mail_label, 4, 0);
            place(*mail_box, 5, 0);
            place(*role_label, 6, 0);
            place(*roles, 7, 0);
            place(*plan_label, 8, 0);
            place(*plans, 9, 0);
            place(*volume_label, 10, 0);
            place(*volume, 11, 0);
            place(*quota_label, 12, 0);
            place(*quota, 13, 0);
            place(*hint, 14, 0);
            place(*actions, 15, 0);
            return;
        }
        grid->SetColumns({AutoLength(), StarLength(1.0f)});
        grid->SetRows(std::vector<GridLength>(10, AutoLength()));
        subtitle->SetTextStyle(graphics::TextStyle{});
        hint->SetTextStyle(graphics::TextStyle{});
        roles->SetOrientation(Orientation::Horizontal);
        roles->SetSpacing(18.0f);
        plans->SetOrientation(Orientation::Horizontal);
        plans->SetSpacing(18.0f);
        for (Label* label : {name_label.Get(), mail_label.Get(),
                             role_label.Get(), plan_label.Get(),
                             volume_label.Get(), quota_label.Get()}) {
            label->SetVerticalAlignment(VerticalAlignment::Center);
        }
        place(*header, 0, 0, 2);
        place(*subtitle, 1, 0, 2);
        place(*name_label, 2, 0);
        place(*name_box, 2, 1);
        place(*mail_label, 3, 0);
        place(*mail_box, 3, 1);
        place(*role_label, 4, 0);
        place(*roles, 4, 1);
        place(*plan_label, 5, 0);
        place(*plans, 5, 1);
        place(*volume_label, 6, 0);
        place(*volume, 6, 1);
        place(*quota_label, 7, 0);
        place(*quota, 7, 1);
        place(*hint, 8, 0, 2);
        place(*actions, 9, 0, 2);
    };
    page->SetNarrowLayout(apply_profile);

    auto body = DockPanel::Create();

    // The menu strip sits above the card so the popup layer gets a real anchor
    // in the running app; every command closes the menu before it runs.
    auto menu = MenuBar::Create();
    menu->AddMenu(L"File", {MenuCommand{L"New", {}}, MenuCommand{L"Open", {}}});
    menu->AddMenu(L"Edit", {MenuCommand{L"Undo", {}}, MenuCommand{L"Redo", {}}});
    if (on_theme) {
        menu->AddMenu(L"View", {
            MenuCommand{L"Light theme", [on_theme] { on_theme(false); }},
            MenuCommand{L"Dark theme", [on_theme] { on_theme(true); }},
        });
    } else {
        menu->AddMenu(L"View", {MenuCommand{L"Theme", {}}});
    }
    menu->SetAttachedProperty(L"Dock", PropertyValue(1));
    body->Add(menu);
    auto card_scroll = ScrollViewer::Create();
    card_scroll->SetChild(card);
    body->Add(card_scroll);

    page->SetChild(body);
    return page;
}

// Primary button palette used by both samples; kept next to the page so the
// golden image and the running window share one look.
inline Ref<StyleSheet> BuildFormStyleSheet() {
    auto style = Style::Create();
    style->SetTargetType(L"Button");
    style->SetTargetKey(L"primary");
    style->Set(L"CornerRadius", PropertyValue(6.0f));

    auto control_template = ControlTemplate::Create();
    TemplatePart background;
    background.background = 0x0067C0u;
    background.border = 0x005A9Eu;
    background.corner_radius = 6.0f;
    control_template->SetPart(L"Background", background);
    TemplatePart content;
    content.foreground = 0xFFFFFFu;
    control_template->SetPart(L"Content", content);
    style->SetTemplate(control_template);

    auto sheet = StyleSheet::Create();
    sheet->Add(style);
    return sheet;
}

}  // namespace nopeui::samples

#endif  // NOPEUI_SAMPLES_FORM_PAGE_H_
