// Covers the grid property row, the spacing setters and the paint and hit
// paths: tracks are already exercised by the layout grid test.

#include "../test_check.h"

#include <cmath>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>

#include "nopeui/controls/border.h"
#include "nopeui/controls/grid.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/layout/attached.h"
#include "nopeui/properties/property_value.h"

namespace {

bool Same(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

}  // namespace

int main() {
    auto grid = nopeui::Grid::Create();

    // A null child is ignored, and the track helpers append in order.
    grid->Add(nopeui::Ref<nopeui::Element>());
    grid->AddColumn(nopeui::GridLength{80.0f, nopeui::GridUnitType::Pixel});
    grid->AddColumn(nopeui::GridLength{1.0f, nopeui::GridUnitType::Star});
    grid->AddRow(nopeui::GridLength{40.0f, nopeui::GridUnitType::Pixel});
    grid->AddRow(nopeui::GridLength{1.0f, nopeui::GridUnitType::Auto});
    NOPEUI_CHECK(grid->Columns().size() == 2);
    NOPEUI_CHECK(grid->Rows().size() == 2);

    // Repeating a spacing changes nothing; a negative one clamps to zero.
    grid->SetColumnSpacing(8.0f);
    grid->SetColumnSpacing(8.0f);
    NOPEUI_CHECK(Same(grid->ColumnSpacing(), 8.0f));
    grid->SetColumnSpacing(-4.0f);
    NOPEUI_CHECK(Same(grid->ColumnSpacing(), 0.0f));
    grid->SetRowSpacing(6.0f);
    grid->SetRowSpacing(6.0f);
    NOPEUI_CHECK(Same(grid->RowSpacing(), 6.0f));
    grid->SetRowSpacing(-1.0f);
    NOPEUI_CHECK(Same(grid->RowSpacing(), 0.0f));

    // The property row reads and writes both spacings and rejects bad values.
    nopeui::PropertyValue value;
    NOPEUI_CHECK(grid->GetProperty(L"ColumnSpacing", &value));
    float number = 0.0f;
    NOPEUI_CHECK(value.AsFloat(&number));
    NOPEUI_CHECK(grid->SetProperty(L"ColumnSpacing", nopeui::PropertyValue(12.0f)));
    NOPEUI_CHECK(Same(grid->ColumnSpacing(), 12.0f));
    NOPEUI_CHECK(grid->SetProperty(L"RowSpacing", nopeui::PropertyValue(4.0f)));
    NOPEUI_CHECK(Same(grid->RowSpacing(), 4.0f));
    NOPEUI_CHECK(!grid->SetProperty(L"RowSpacing", nopeui::PropertyValue(L"wide")));
    NOPEUI_CHECK(!grid->SetProperty(L"Missing", nopeui::PropertyValue(1.0f)));

    // Two children in the first row, the second spanning the star column.
    auto first = nopeui::Border::Create();
    first->SetWidth(60.0f);
    first->SetHeight(30.0f);
    auto second = nopeui::Border::Create();
    second->SetAttachedProperty(L"Grid.Column", nopeui::PropertyValue(1));
    second->SetWidth(20.0f);
    second->SetHeight(30.0f);
    nopeui::Element* first_element = first.Get();
    nopeui::Element* second_element = second.Get();
    grid->Add(nopeui::Ref<nopeui::Element>(first));
    grid->Add(nopeui::Ref<nopeui::Element>(second));

    nopeui::GridCell cell = nopeui::ReadGridCell(*second_element);
    NOPEUI_CHECK(cell.column == 1);
    NOPEUI_CHECK(cell.row == 0);
    NOPEUI_CHECK(cell.row_span == 1);
    NOPEUI_CHECK(cell.column_span == 1);

    grid->Measure(nopeui::Size{320.0f, 200.0f});
    grid->Arrange(nopeui::Rect{0.0f, 0.0f, 320.0f, 200.0f});

    // The second column starts after the fixed one plus the spacing.
    NOPEUI_CHECK(Same(first_element->Bounds().x, 0.0f));
    NOPEUI_CHECK(second_element->Bounds().x >= 80.0f);

    // Hit testing lands on the child, not the panel.
    NOPEUI_CHECK(grid->HitTest(nopeui::Point{5.0f, 5.0f}) != grid.Get());

    // A painted frame walks the children inside the clip.
    auto surface = nopeui::graphics::OffscreenSurface::Create(320, 200);
    NOPEUI_CHECK(surface.ok());
    NOPEUI_CHECK(surface.value()->BeginDraw().ok());
    grid->Paint(surface.value()->Target());
    NOPEUI_CHECK(surface.value()->EndDraw().ok());

    // Changing tracks between measure and arrange must not read stale sizes:
    // a size callback can reconfigure the grid during a layout pass.
    {
        auto late = nopeui::Grid::Create();
        auto late_child = nopeui::Border::Create();
        late_child->SetAttachedProperty(L"Grid.Column", nopeui::PropertyValue(1));
        late_child->SetWidth(20.0f);
        late_child->SetHeight(20.0f);
        nopeui::Element* late_element = late_child.Get();
        late->Add(nopeui::Ref<nopeui::Element>(late_child));

        late->Measure(nopeui::Size{320.0f, 200.0f});
        late->SetColumns({nopeui::PixelLength(100.0f), nopeui::StarLength(1.0f)});
        late->Arrange(nopeui::Rect{0.0f, 0.0f, 320.0f, 200.0f});
        NOPEUI_CHECK(Same(late_element->Bounds().x, 100.0f));
        NOPEUI_CHECK(Same(late_element->Bounds().width, 20.0f));
    }

    return 0;
}
