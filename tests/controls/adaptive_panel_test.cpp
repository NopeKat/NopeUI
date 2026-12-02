// Covers the container query: the adaptive panel reads its own width, not the
// window width, so a card inside a narrow grid cell goes narrow even when the
// window itself is wide.

#include "../test_check.h"

#include <cmath>

#include "nopeui/controls/adaptive_panel.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/grid.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/layout_types.h"

namespace {

bool Near(float left, float right) {
    return std::fabs(left - right) < 0.01f;
}

}  // namespace

int main() {
    // Tier changes follow the panel's own width and fire once per crossing.
    {
        auto panel = nopeui::AdaptivePanel::Create();
        panel->SetBreakpoints(300.0f, 600.0f);
        int tier_calls = 0;
        int narrow_calls = 0;
        nopeui::WidthTier last = nopeui::WidthTier::Wide;
        panel->SetTierLayout([&](nopeui::WidthTier tier) {
            last = tier;
            ++tier_calls;
        });
        panel->SetNarrowLayout([&](bool narrow) {
            if (narrow) {
                ++narrow_calls;
            }
        });
        NOPEUI_CHECK(panel->Breakpoint() == 300.0f);
        NOPEUI_CHECK(panel->MediumBreakpoint() == 600.0f);

        panel->Measure(nopeui::Size{700.0f, 200.0f});
        panel->Arrange(nopeui::Rect{0.0f, 0.0f, 700.0f, 200.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Wide);
        NOPEUI_CHECK(tier_calls == 0);

        panel->Measure(nopeui::Size{250.0f, 200.0f});
        panel->Arrange(nopeui::Rect{0.0f, 0.0f, 250.0f, 200.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Narrow);
        NOPEUI_CHECK(panel->IsNarrow());
        NOPEUI_CHECK(last == nopeui::WidthTier::Narrow);
        NOPEUI_CHECK(narrow_calls == 1);

        panel->Measure(nopeui::Size{450.0f, 200.0f});
        panel->Arrange(nopeui::Rect{0.0f, 0.0f, 450.0f, 200.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Medium);
        NOPEUI_CHECK(!panel->IsNarrow());
        NOPEUI_CHECK(tier_calls == 2);

        // A width that stays inside the same band does not report again.
        panel->Measure(nopeui::Size{500.0f, 200.0f});
        panel->Arrange(nopeui::Rect{0.0f, 0.0f, 500.0f, 200.0f});
        NOPEUI_CHECK(tier_calls == 2);

        // Invalid breakpoints are ignored instead of producing an empty band.
        panel->SetBreakpoints(600.0f, 300.0f);
        NOPEUI_CHECK(panel->Breakpoint() == 300.0f);
        NOPEUI_CHECK(panel->MediumBreakpoint() == 600.0f);
    }

    // A card in a narrow grid cell goes narrow while the grid stays wide.
    {
        auto grid = nopeui::Grid::Create();
        grid->SetColumns({nopeui::StarLength(1.0f), nopeui::StarLength(3.0f)});
        grid->SetRows({nopeui::StarLength(1.0f)});
        auto card = nopeui::AdaptivePanel::Create();
        card->SetBreakpoints(300.0f, 600.0f);
        grid->Add(card);

        grid->Measure(nopeui::Size{1200.0f, 300.0f});
        grid->Arrange(nopeui::Rect{0.0f, 0.0f, 1200.0f, 300.0f});
        NOPEUI_CHECK(Near(card->Bounds().width, 300.0f));
        NOPEUI_CHECK(card->Tier() == nopeui::WidthTier::Medium);

        // The same card in the wide column stays wide.
        auto grid2 = nopeui::Grid::Create();
        grid2->SetColumns({nopeui::StarLength(1.0f), nopeui::StarLength(3.0f)});
        grid2->SetRows({nopeui::StarLength(1.0f)});
        auto card2 = nopeui::AdaptivePanel::Create();
        card2->SetBreakpoints(300.0f, 600.0f);
        card2->SetAttachedProperty(
            nopeui::GridColumnProperty(), nopeui::PropertyValue(1));
        grid2->Add(card2);
        grid2->Measure(nopeui::Size{1200.0f, 300.0f});
        grid2->Arrange(nopeui::Rect{0.0f, 0.0f, 1200.0f, 300.0f});
        NOPEUI_CHECK(Near(card2->Bounds().width, 900.0f));
        NOPEUI_CHECK(card2->Tier() == nopeui::WidthTier::Wide);
    }

    return 0;
}
