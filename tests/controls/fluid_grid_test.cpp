// Covers the fluid grid: the column count follows the offered width, cells
// share it evenly and rows take the height of their tallest child.

#include "../test_check.h"

#include <cmath>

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
    }

    return 0;
}
