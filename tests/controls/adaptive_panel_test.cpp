// Covers the container query: the adaptive panel reads its own width, not the
// window width, so a card inside a narrow grid cell goes narrow even when the
// window itself is wide.

#include "../test_check.h"

#include <cmath>
#include <string>
#include <vector>

#include "nopeui/controls/adaptive_panel.h"
#include "nopeui/controls/border.h"
#include "nopeui/controls/flex_panel.h"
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

    // A short panel drops one band, so the band can be read from both axes.
    {
        auto panel = nopeui::AdaptivePanel::Create();
        panel->SetBreakpoints(300.0f, 600.0f);
        NOPEUI_CHECK(panel->HeightBreakpoint() == 0.0f);
        NOPEUI_CHECK(panel->SizeTier(700.0f, 100.0f) == nopeui::WidthTier::Wide);
        panel->SetHeightBreakpoint(200.0f);
        NOPEUI_CHECK(Near(panel->HeightBreakpoint(), 200.0f));
        NOPEUI_CHECK(panel->SizeTier(700.0f, 300.0f) == nopeui::WidthTier::Wide);
        NOPEUI_CHECK(panel->SizeTier(700.0f, 150.0f) == nopeui::WidthTier::Medium);
        NOPEUI_CHECK(panel->SizeTier(500.0f, 150.0f) == nopeui::WidthTier::Narrow);
        NOPEUI_CHECK(panel->SizeTier(200.0f, 150.0f) == nopeui::WidthTier::Narrow);

        // The band handler follows a height change, not just a width change.
        int tier_calls = 0;
        panel->SetTierLayout([&](nopeui::WidthTier) { ++tier_calls; });
        const auto pass = [&panel](nopeui::Size size) {
            const nopeui::Rect slot{0.0f, 0.0f, size.width, size.height};
            for (int index = 0; index < 2; ++index) {
                panel->Measure(size);
                panel->Arrange(slot);
            }
        };
        pass(nopeui::Size{700.0f, 300.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Wide);
        pass(nopeui::Size{700.0f, 150.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Medium);
        NOPEUI_CHECK(tier_calls == 1);
        pass(nopeui::Size{700.0f, 320.0f});
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Wide);

        // Zero turns the height rule back off.
        panel->SetHeightBreakpoint(0.0f);
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Wide);
        NOPEUI_CHECK(panel->SizeTier(700.0f, 10.0f) == nopeui::WidthTier::Wide);
    }

    // The size handler sees both dimensions and runs ahead of the width only
    // handler, so a query that needs the height can win before the restyle.
    {
        auto panel = nopeui::AdaptivePanel::Create();
        std::vector<std::string> order;
        float seen_width = 0.0f;
        float seen_height = 0.0f;
        panel->SetSizeLayout([&](float width, float height) {
            order.push_back("size");
            seen_width = width;
            seen_height = height;
        });
        panel->SetResizeLayout([&](float) { order.push_back("resize"); });

        const auto pass = [&panel](nopeui::Size size) {
            const nopeui::Rect slot{0.0f, 0.0f, size.width, size.height};
            for (int index = 0; index < 2; ++index) {
                panel->Measure(size);
                panel->Arrange(slot);
            }
        };

        pass(nopeui::Size{700.0f, 200.0f});
        NOPEUI_CHECK(order.size() == 2);
        NOPEUI_CHECK(Near(seen_width, 700.0f));
        NOPEUI_CHECK(Near(seen_height, 200.0f));
        NOPEUI_CHECK(order[0] == "size");
        NOPEUI_CHECK(order[1] == "resize");

        // A height only change reaches the size handler but is not a resize as
        // far as the width handler is concerned.
        order.clear();
        pass(nopeui::Size{700.0f, 320.0f});
        NOPEUI_CHECK(order.size() == 1);
        NOPEUI_CHECK(order[0] == "size");
        NOPEUI_CHECK(Near(seen_height, 320.0f));

        // Rearranging at the same size reports nothing.
        order.clear();
        pass(nopeui::Size{700.0f, 320.0f});
        NOPEUI_CHECK(order.empty());
    }

    // A tier handler may restructure children. The handler runs between passes,
    // so the panel's own height follows the new child layout instead of staying
    // at the height measured before the switch.
    {
        auto panel = nopeui::AdaptivePanel::Create();
        panel->SetBreakpoints(320.0f, 640.0f);
        auto chips = nopeui::FlexPanel::Create(8.0f);
        chips->SetDirection(nopeui::FlexDirection::Row);
        for (int index = 0; index < 3; ++index) {
            auto chip = nopeui::Border::Create();
            chip->SetWidth(80.0f);
            chip->SetHeight(30.0f);
            chips->Add(chip);
        }
        panel->SetChild(chips);
        panel->SetTierLayout([chips](nopeui::WidthTier tier) {
            chips->SetDirection(tier == nopeui::WidthTier::Narrow
                ? nopeui::FlexDirection::Column
                : nopeui::FlexDirection::Row);
        });

        // The window runs one more pass after a handler asks for a relayout.
        const nopeui::Size available{300.0f, 400.0f};
        const nopeui::Rect slot{0.0f, 0.0f, 300.0f, 400.0f};
        for (int pass = 0; pass < 2; ++pass) {
            panel->Measure(available);
            panel->Arrange(slot);
        }
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Narrow);
        // Three stacked chips plus the one pixel outline on both edges.
        NOPEUI_CHECK(Near(panel->DesiredSize().height, 108.0f));

        // Back to a wide panel: one row again, so the height shrinks.
        const nopeui::Size wide{800.0f, 400.0f};
        const nopeui::Rect wide_slot{0.0f, 0.0f, 800.0f, 400.0f};
        for (int pass = 0; pass < 2; ++pass) {
            panel->Measure(wide);
            panel->Arrange(wide_slot);
        }
        NOPEUI_CHECK(panel->Tier() == nopeui::WidthTier::Wide);
        NOPEUI_CHECK(Near(panel->DesiredSize().height, 32.0f));
    }

    return 0;
}
