#include "../test_check.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include "nopeui/base/geometry.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/layout/layout_types.h"
#include "nopeui/markup/xaml.h"

namespace {

// Attribute value converters are reachable from markup only, so every case here
// loads a page and reads the converted value back off the element.
std::wstring Page(std::wstring_view content) {
    return L"<StackPanel xmlns=\"https://nopeui.local/xaml\" "
           L"xmlns:x=\"https://nopeui.local/xaml\">" +
           std::wstring(content) + L"</StackPanel>";
}

bool LoadPage(std::wstring_view content, nopeui::xaml::LoadResult* out) {
    auto result = nopeui::xaml::Load(Page(content));
    if (!result.ok()) {
        return false;
    }
    *out = std::move(result.value());
    return true;
}

bool LoadFails(std::wstring_view content) {
    return !nopeui::xaml::Load(Page(content)).ok();
}

bool near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

bool SameThickness(const nopeui::Thickness& thickness, float left, float top,
                   float right, float bottom) {
    return near(thickness.left, left) && near(thickness.top, top) &&
           near(thickness.right, right) && near(thickness.bottom, bottom);
}

bool SameLength(const nopeui::GridLength& length, nopeui::GridUnitType unit,
                float value) {
    return length.unit == unit && near(length.value, value);
}

}  // namespace

int main() {
    // One value repeats on all four edges.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(LoadPage(L"<Border x:Name=\"box\" Margin=\"4\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(SameThickness(box->Margin(), 4.0f, 4.0f, 4.0f, 4.0f));
    }
    // Two values are horizontal then vertical.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(LoadPage(L"<Border x:Name=\"box\" Margin=\"1,2\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(SameThickness(box->Margin(), 1.0f, 2.0f, 1.0f, 2.0f));
    }
    // Four values are left, top, right, bottom.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(
            LoadPage(L"<Border x:Name=\"box\" Margin=\"1,2,3,4\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(SameThickness(box->Margin(), 1.0f, 2.0f, 3.0f, 4.0f));
    }
    // Surrounding blanks and signed decimals are accepted.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(
            LoadPage(L"<Border x:Name=\"box\" Margin=\" 1.5 , -2 \"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(SameThickness(box->Margin(), 1.5f, -2.0f, 1.5f, -2.0f));
    }
    // Three values and non numeric values are rejected.
    NOPEUI_CHECK(LoadFails(L"<Border Margin=\"1,2,3\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Margin=\"1,2,3,4,5\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Margin=\"auto\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Margin=\"\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Margin=\"1,,\"/>"));
    // A single float keeps the plain decimal path.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(LoadPage(L"<Border x:Name=\"box\" Width=\" 12.5 \"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(near(box->Width(), 12.5f));
    }
    NOPEUI_CHECK(LoadFails(L"<Border Width=\"12px\"/>"));

    // Colors accept a 0x or # prefix followed by exactly six hex digits.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(
            LoadPage(L"<Border x:Name=\"box\" Foreground=\"#0067C0\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x0067C0u);
    }
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(
            LoadPage(L"<Border x:Name=\"box\" Foreground=\"0x0067c0\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x0067C0u);
    }
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(
            LoadPage(L"<Border x:Name=\"box\" Foreground=\"0067C0\"/>", &page));
        auto* box = dynamic_cast<nopeui::Border*>(page.Find(L"box"));
        NOPEUI_CHECK(box != nullptr);
        NOPEUI_CHECK(box->ForegroundOr(0u) == 0x0067C0u);
    }
    // Wrong digit counts and non hex digits are rejected.
    NOPEUI_CHECK(LoadFails(L"<Border Foreground=\"#067C0\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Foreground=\"#0067C0FF\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Foreground=\"#GGGGGG\"/>"));
    NOPEUI_CHECK(LoadFails(L"<Border Foreground=\"red\"/>"));

    // Grid tracks: fixed pixels, Auto, and star weights.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(LoadPage(
            L"<Grid x:Name=\"grid\">"
            L"<Grid.ColumnDefinitions>"
            L"<ColumnDefinition Width=\"120\"/>"
            L"<ColumnDefinition Width=\"Auto\"/>"
            L"<ColumnDefinition Width=\"2*\"/>"
            L"<ColumnDefinition Width=\"*\"/>"
            L"</Grid.ColumnDefinitions>"
            L"<Grid.RowDefinitions>"
            L"<RowDefinition Height=\"40\"/>"
            L"<RowDefinition/>"
            L"</Grid.RowDefinitions>"
            L"</Grid>",
            &page));
        auto* grid = dynamic_cast<nopeui::Grid*>(page.Find(L"grid"));
        NOPEUI_CHECK(grid != nullptr);
        const auto& columns = grid->Columns();
        NOPEUI_CHECK(columns.size() == 4);
        NOPEUI_CHECK(SameLength(columns[0], nopeui::GridUnitType::Pixel, 120.0f));
        NOPEUI_CHECK(SameLength(columns[1], nopeui::GridUnitType::Auto, 0.0f));
        NOPEUI_CHECK(SameLength(columns[2], nopeui::GridUnitType::Star, 2.0f));
        NOPEUI_CHECK(SameLength(columns[3], nopeui::GridUnitType::Star, 1.0f));
        const auto& rows = grid->Rows();
        NOPEUI_CHECK(rows.size() == 2);
        NOPEUI_CHECK(SameLength(rows[0], nopeui::GridUnitType::Pixel, 40.0f));
        NOPEUI_CHECK(SameLength(rows[1], nopeui::GridUnitType::Auto, 0.0f));
    }
    // Star weights survive blanks around the whole value.
    {
        nopeui::xaml::LoadResult page;
        NOPEUI_CHECK(LoadPage(
            L"<Grid x:Name=\"grid\">"
            L"<Grid.ColumnDefinitions>"
            L"<ColumnDefinition Width=\" 1.5* \"/>"
            L"</Grid.ColumnDefinitions>"
            L"</Grid>",
            &page));
        auto* grid = dynamic_cast<nopeui::Grid*>(page.Find(L"grid"));
        NOPEUI_CHECK(grid != nullptr);
        NOPEUI_CHECK(grid->Columns().size() == 1);
        NOPEUI_CHECK(
            SameLength(grid->Columns()[0], nopeui::GridUnitType::Star, 1.5f));
    }
    // Bad track sizes and mismatched track elements are rejected.
    NOPEUI_CHECK(LoadFails(
        L"<Grid><Grid.ColumnDefinitions>"
        L"<ColumnDefinition Width=\"abc\"/>"
        L"</Grid.ColumnDefinitions></Grid>"));
    NOPEUI_CHECK(LoadFails(
        L"<Grid><Grid.ColumnDefinitions>"
        L"<ColumnDefinition Width=\"2*p\"/>"
        L"</Grid.ColumnDefinitions></Grid>"));
    NOPEUI_CHECK(LoadFails(
        L"<Grid><Grid.ColumnDefinitions>"
        L"<RowDefinition Height=\"10\"/>"
        L"</Grid.ColumnDefinitions></Grid>"));
    NOPEUI_CHECK(LoadFails(
        L"<Grid><Grid.RowDefinitions>"
        L"<RowDefinition Height=\"\"/>"
        L"</Grid.RowDefinitions></Grid>"));
    NOPEUI_CHECK(LoadFails(
        L"<StackPanel><Grid.ColumnDefinitions>"
        L"<ColumnDefinition Width=\"1*\"/>"
        L"</Grid.ColumnDefinitions></StackPanel>"));

    return 0;
}
