// Covers the fluid grid: the column count follows the offered width, cells
// share it evenly and rows take the height of their tallest child.

#include "../test_check.h"

#include <cmath>
#include <string>

#include "nopeui/controls/border.h"
#include "nopeui/controls/fluid_grid.h"
#include "nopeui/properties/property_value.h"

namespace {

bool Near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

nopeui::Ref<nopeui::Border> Box(float width, float height) {
    auto border = nopeui::Border::Create();
    border->SetWidth(width);
    border->SetHeight(height);
    return border;
}

}  // namespace

int main() {
    // Column count: with a 240 DIP floor and a 12 DIP gap, a width of 1000 fits
    // four columns, a width of 700 fits two and a width of 300 fits one.
    {
        auto grid = nopeui::FluidGrid::Create();
        NOPEUI_CHECK(Near(grid->MinItemWidth(), 240.0f));
        NOPEUI_CHECK(grid->ColumnsFor(1000.0f) == 4);
        NOPEUI_CHECK(grid->ColumnsFor(700.0f) == 2);
        NOPEUI_CHECK(grid->ColumnsFor(300.0f) == 1);
        NOPEUI_CHECK(grid->ColumnsFor(0.0f) == 1);
        grid->SetMaxColumns(2);
        NOPEUI_CHECK(grid->ColumnsFor(1000.0f) == 2);
        grid->SetMaxColumns(0);
        grid->SetMinItemWidth(100.0f);
        NOPEUI_CHECK(grid->ColumnsFor(1000.0f) == 9);
    }

    // Children flow across the columns and wrap into rows, each cell taking its
    // share of the width minus the gaps.
    {
        auto grid = nopeui::FluidGrid::Create();
        grid->SetMinItemWidth(200.0f);
        grid->SetColumnSpacing(10.0f);
        grid->SetRowSpacing(6.0f);
        for (int index = 0; index < 5; ++index) {
            grid->Add(nopeui::Ref<nopeui::Element>(Box(50.0f, 40.0f)));
        }
        grid->Measure(nopeui::Size{650.0f, 400.0f});
        grid->Arrange(nopeui::Rect{0.0f, 0.0f, 650.0f, 400.0f});
        // Three cells fit: (650 - 2 * 10) / 3 = 210 wide.
        NOPEUI_CHECK(grid->ColumnCount() == 3);
        const auto& children = grid->Children();
        NOPEUI_CHECK(Near(children[0]->Bounds().width, 210.0f));
        NOPEUI_CHECK(Near(children[1]->Bounds().x, 220.0f));
        NOPEUI_CHECK(Near(children[2]->Bounds().x, 440.0f));
        NOPEUI_CHECK(Near(children[3]->Bounds().y, 46.0f));
        NOPEUI_CHECK(Near(children[3]->Bounds().x, 0.0f));
        NOPEUI_CHECK(Near(grid->RowHeight(0), 40.0f));
    }

    // A row is as tall as its tallest child, and the next row starts below it.
    {
        auto grid = nopeui::FluidGrid::Create();
        grid->SetMinItemWidth(150.0f);
        grid->SetColumnSpacing(0.0f);
        grid->SetRowSpacing(8.0f);
        auto short_box = Box(10.0f, 20.0f);
        auto tall_box = Box(10.0f, 90.0f);
        nopeui::Element* top = short_box.Get();
        nopeui::Element* bottom = nullptr;
        grid->Add(nopeui::Ref<nopeui::Element>(short_box));
        grid->Add(nopeui::Ref<nopeui::Element>(tall_box));
        auto next = Box(10.0f, 10.0f);
        bottom = next.Get();
        grid->Add(nopeui::Ref<nopeui::Element>(next));
        grid->Measure(nopeui::Size{400.0f, 400.0f});
        grid->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 400.0f});
        NOPEUI_CHECK(grid->ColumnCount() == 2);
        NOPEUI_CHECK(Near(top->Bounds().height, 90.0f));
        NOPEUI_CHECK(Near(bottom->Bounds().y, 98.0f));
        NOPEUI_CHECK(grid->DesiredSize().height > 90.0f);
    }

    // The properties are readable and writable through the control table.
    {
        auto grid = nopeui::FluidGrid::Create();
        nopeui::PropertyValue value;
        NOPEUI_CHECK(grid->GetProperty(L"ColumnSpacing", &value));
        NOPEUI_CHECK(grid->SetProperty(L"ColumnSpacing", nopeui::PropertyValue(4.0f)));
        NOPEUI_CHECK(Near(grid->ColumnSpacing(), 4.0f));
        NOPEUI_CHECK(grid->SetProperty(L"MaxColumns", nopeui::PropertyValue(3)));
        NOPEUI_CHECK(grid->MaxColumns() == 3);
        NOPEUI_CHECK(!grid->SetProperty(L"MaxColumns", nopeui::PropertyValue(L"two")));
        NOPEUI_CHECK(!grid->SetProperty(L"Missing", nopeui::PropertyValue(1)));
        NOPEUI_CHECK(grid->SetProperty(L"Justify", nopeui::PropertyValue(std::wstring(L"Center"))));
        NOPEUI_CHECK(grid->Justify() == nopeui::FluidJustify::Center);
        NOPEUI_CHECK(!grid->SetProperty(L"Justify", nopeui::PropertyValue(std::wstring(L"Middle"))));
        NOPEUI_CHECK(grid->Justify() == nopeui::FluidJustify::Center);
    }

    // Justification decides what happens to the width the items do not use.
    // Three items of 80, 50 and 80 in a 500 DIP row with a 10 DIP gap leave 270
    // DIP over: the row is the full width in every mode, only the placement
    // changes.
    {
        const auto build = [] {
            auto grid = nopeui::FluidGrid::Create();
            grid->SetMinItemWidth(80.0f);
            grid->SetColumnSpacing(10.0f);
            grid->SetRowSpacing(0.0f);
            for (const float width : {80.0f, 50.0f, 80.0f}) {
                grid->Add(nopeui::Ref<nopeui::Element>(Box(width, 30.0f)));
            }
            return grid;
        };
        const auto lay_out = [](nopeui::FluidGrid& grid) {
            grid.Measure(nopeui::Size{500.0f, 200.0f});
            grid.Arrange(nopeui::Rect{0.0f, 0.0f, 500.0f, 200.0f});
        };

        // Stretch is the default: every item fills its cell of 92 DIP.
        auto stretched = build();
        NOPEUI_CHECK(stretched->Justify() == nopeui::FluidJustify::Stretch);
        lay_out(*stretched);
        NOPEUI_CHECK(Near(stretched->Children()[0]->Bounds().width, 92.0f));
        NOPEUI_CHECK(Near(stretched->Children()[1]->Bounds().x, 102.0f));

        auto started = build();
        started->SetJustify(nopeui::FluidJustify::Start);
        lay_out(*started);
        NOPEUI_CHECK(Near(started->Children()[0]->Bounds().width, 80.0f));
        NOPEUI_CHECK(Near(started->Children()[0]->Bounds().x, 0.0f));
        NOPEUI_CHECK(Near(started->Children()[1]->Bounds().x, 90.0f));
        NOPEUI_CHECK(Near(started->Children()[2]->Bounds().x, 150.0f));

        auto centered = build();
        centered->SetJustify(nopeui::FluidJustify::Center);
        lay_out(*centered);
        NOPEUI_CHECK(Near(centered->Children()[0]->Bounds().x, 135.0f));
        NOPEUI_CHECK(Near(centered->Children()[2]->Bounds().x, 285.0f));

        auto ended = build();
        ended->SetJustify(nopeui::FluidJustify::End);
        lay_out(*ended);
        NOPEUI_CHECK(Near(ended->Children()[0]->Bounds().x, 270.0f));
        NOPEUI_CHECK(Near(ended->Children()[2]->Bounds().x + 80.0f, 500.0f));

        // Space between turns the slack into gap: 10 + 270 / 2 = 145.
        auto spaced = build();
        spaced->SetJustify(nopeui::FluidJustify::SpaceBetween);
        lay_out(*spaced);
        NOPEUI_CHECK(Near(spaced->Children()[0]->Bounds().x, 0.0f));
        NOPEUI_CHECK(Near(spaced->Children()[1]->Bounds().x, 225.0f));
        NOPEUI_CHECK(Near(spaced->Children()[2]->Bounds().x, 420.0f));
        NOPEUI_CHECK(Near(spaced->Children()[2]->Bounds().x + 80.0f, 500.0f));

        // A single item has no gap to grow, so it stays at the leading edge.
        auto single = nopeui::FluidGrid::Create();
        single->SetJustify(nopeui::FluidJustify::SpaceBetween);
        single->Add(nopeui::Ref<nopeui::Element>(Box(80.0f, 30.0f)));
        lay_out(*single);
        NOPEUI_CHECK(Near(single->Children()[0]->Bounds().x, 0.0f));

        // Column align moves an item inside its own track but leaves the track
        // where it is. Five tracks of 92 DIP at 0, 102 and 204 hold items of
        // 80, 50 and 80: 6, 21 and 6 DIP of slack go on each side.
        auto track_center = build();
        track_center->SetJustify(nopeui::FluidJustify::Start);
        track_center->SetColumnAlign(nopeui::FluidAlign::Center);
        lay_out(*track_center);
        NOPEUI_CHECK(Near(track_center->Children()[0]->Bounds().x, 6.0f));
        NOPEUI_CHECK(Near(track_center->Children()[1]->Bounds().x, 123.0f));
        NOPEUI_CHECK(Near(track_center->Children()[2]->Bounds().x, 210.0f));

        auto track_end = build();
        track_end->SetJustify(nopeui::FluidJustify::Start);
        track_end->SetColumnAlign(nopeui::FluidAlign::Bottom);
        lay_out(*track_end);
        NOPEUI_CHECK(Near(track_end->Children()[0]->Bounds().x, 12.0f));
        NOPEUI_CHECK(Near(track_end->Children()[1]->Bounds().x, 144.0f));
        NOPEUI_CHECK(Near(track_end->Children()[2]->Bounds().x, 216.0f));

        // The packed modes move whole rows, so the track align steps aside.
        auto packed = build();
        packed->SetJustify(nopeui::FluidJustify::Center);
        packed->SetColumnAlign(nopeui::FluidAlign::Bottom);
        lay_out(*packed);
        NOPEUI_CHECK(Near(packed->Children()[0]->Bounds().x, 135.0f));
        NOPEUI_CHECK(Near(packed->Children()[2]->Bounds().x, 285.0f));

        // The mode travels through a markup friendly string too.
        NOPEUI_CHECK(packed->SetProperty(
            L"ColumnAlign", nopeui::PropertyValue(std::wstring(L"Center"))));
        NOPEUI_CHECK(packed->ColumnAlign() == nopeui::FluidAlign::Center);
        NOPEUI_CHECK(!packed->SetProperty(
            L"ColumnAlign", nopeui::PropertyValue(std::wstring(L"Middle"))));
        NOPEUI_CHECK(packed->ColumnAlign() == nopeui::FluidAlign::Center);
    }


    // A fluid floor lets the cards grow with the grid instead of always packing
    // the smallest cell: 160 DIP at 520, 220 DIP at 1200, linear in between.
    {
        auto grid = nopeui::FluidGrid::Create();
        grid->SetColumnSpacing(12.0f);
        NOPEUI_CHECK(!grid->HasFluidMinItemWidth());
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(1000.0f), 240.0f));
        grid->SetFluidMinItemWidth(520.0f, 1200.0f, 160.0f, 220.0f);
        NOPEUI_CHECK(grid->HasFluidMinItemWidth());
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(520.0f), 160.0f));
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(1200.0f), 220.0f));
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(860.0f), 190.0f));
        // Columns: 532 / 172, 872 / 202 and 1212 / 232.
        NOPEUI_CHECK(grid->ColumnsFor(520.0f) == 3);
        NOPEUI_CHECK(grid->ColumnsFor(860.0f) == 4);
        NOPEUI_CHECK(grid->ColumnsFor(1200.0f) == 5);
        // The ends hold past the range instead of drifting.
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(300.0f), 160.0f));
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(2000.0f), 220.0f));

        // The four numbers travel through one markup friendly string.
        nopeui::PropertyValue fluid_value;
        NOPEUI_CHECK(grid->GetProperty(L"FluidMinItemWidth", &fluid_value));
        std::wstring fluid_text;
        NOPEUI_CHECK(fluid_value.AsString(&fluid_text));
        NOPEUI_CHECK(fluid_text == L"520 1200 160 220");
        NOPEUI_CHECK(grid->SetProperty(
            L"FluidMinItemWidth", nopeui::PropertyValue(std::wstring(L"600 1100 170 220"))));
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(600.0f), 170.0f));
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(1100.0f), 220.0f));
        NOPEUI_CHECK(!grid->SetProperty(
            L"FluidMinItemWidth", nopeui::PropertyValue(std::wstring(L"600 1100"))));
        NOPEUI_CHECK(grid->SetProperty(
            L"FluidMinItemWidth", nopeui::PropertyValue(std::wstring())));
        NOPEUI_CHECK(!grid->HasFluidMinItemWidth());
        NOPEUI_CHECK(Near(grid->MinItemWidthFor(1000.0f), 240.0f));

        // A reversed or empty range is refused, as is a non positive floor.
        grid->ClearFluidMinItemWidth();
        NOPEUI_CHECK(!grid->HasFluidMinItemWidth());
        grid->SetFluidMinItemWidth(1200.0f, 520.0f, 160.0f, 220.0f);
        NOPEUI_CHECK(!grid->HasFluidMinItemWidth());
        grid->SetFluidMinItemWidth(520.0f, 1200.0f, 0.0f, 220.0f);
        NOPEUI_CHECK(!grid->HasFluidMinItemWidth());
    }

    // The vertical align decides where a short item sits inside a taller row.
    {
        const auto build = [] {
            auto grid = nopeui::FluidGrid::Create();
            grid->SetMinItemWidth(80.0f);
            grid->SetColumnSpacing(0.0f);
            grid->SetRowSpacing(0.0f);
            for (const float height : {20.0f, 60.0f, 40.0f}) {
                grid->Add(nopeui::Ref<nopeui::Element>(Box(60.0f, height)));
            }
            return grid;
        };
        const auto lay_out = [](nopeui::FluidGrid& grid) {
            grid.Measure(nopeui::Size{500.0f, 200.0f});
            grid.Arrange(nopeui::Rect{0.0f, 0.0f, 500.0f, 200.0f});
        };

        auto stretched = build();
        NOPEUI_CHECK(stretched->Align() == nopeui::FluidAlign::Stretch);
        lay_out(*stretched);
        NOPEUI_CHECK(Near(stretched->Children()[0]->Bounds().height, 60.0f));

        auto top = build();
        top->SetAlign(nopeui::FluidAlign::Top);
        lay_out(*top);
        NOPEUI_CHECK(Near(top->Children()[0]->Bounds().y, 0.0f));
        NOPEUI_CHECK(Near(top->Children()[0]->Bounds().height, 20.0f));
        NOPEUI_CHECK(Near(top->Children()[2]->Bounds().y, 0.0f));

        auto centered = build();
        centered->SetAlign(nopeui::FluidAlign::Center);
        lay_out(*centered);
        NOPEUI_CHECK(Near(centered->Children()[0]->Bounds().y, 20.0f));
        NOPEUI_CHECK(Near(centered->Children()[2]->Bounds().y, 10.0f));

        auto bottom = build();
        bottom->SetAlign(nopeui::FluidAlign::Bottom);
        lay_out(*bottom);
        NOPEUI_CHECK(Near(bottom->Children()[0]->Bounds().y, 40.0f));
        NOPEUI_CHECK(Near(bottom->Children()[2]->Bounds().y, 20.0f));

        // The align is also reachable from the property table.
        NOPEUI_CHECK(bottom->SetProperty(
            L"Align", nopeui::PropertyValue(std::wstring(L"Center"))));
        NOPEUI_CHECK(bottom->Align() == nopeui::FluidAlign::Center);
        NOPEUI_CHECK(!bottom->SetProperty(
            L"Align", nopeui::PropertyValue(std::wstring(L"Middle"))));
    }

    return 0;
}
