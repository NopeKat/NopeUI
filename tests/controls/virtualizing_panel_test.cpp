// The virtualization base: only rows near the viewport get containers, and
// those containers are recycled instead of growing with the item count.

#include "../test_check.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "nopeui/controls/virtualizing_panel.h"

namespace {

class Cell final : public nopeui::Element {
public:
    static nopeui::Ref<Cell> Create() noexcept {
        return nopeui::Ref<Cell>(new Cell());
    }

    void SetLabel(std::wstring label) noexcept {
        label_ = std::move(label);
    }
    const std::wstring& Label() const noexcept {
        return label_;
    }
    bool IsFocusable() const noexcept override {
        return true;
    }

protected:
    nopeui::Size MeasureOverride(nopeui::Size available) noexcept override {
        return nopeui::Size{available.width, std::min(available.height, 32.0f)};
    }
    void PaintContent(ID2D1RenderTarget*) noexcept override {}

private:
    std::wstring label_;
};

}  // namespace

int main() {
    // Pure range math, including the overscan and the empty case.
    const auto head = nopeui::VisibleIndexRange(100.0f, 0.0f, 10.0f, 1000);
    NOPEUI_CHECK(head.first == 0);
    NOPEUI_CHECK(head.second == 11);
    const auto middle = nopeui::VisibleIndexRange(100.0f, 500.0f, 10.0f, 1000, 0);
    NOPEUI_CHECK(middle.first == 50);
    NOPEUI_CHECK(middle.second == 60);
    const auto empty = nopeui::VisibleIndexRange(0.0f, 0.0f, 10.0f, 100);
    NOPEUI_CHECK(empty.first == nopeui::kNoItemIndex);
    NOPEUI_CHECK(empty.second == nopeui::kNoItemIndex);

    auto panel = nopeui::VirtualizingPanel::Create();
    panel->SetItemHeight(32.0f);
    panel->SetItemCount(100000);

    int created = 0;
    int bound = 0;
    panel->Generator().Configure(
        [&] {
            ++created;
            return Cell::Create();
        },
        [&](nopeui::Element* element, std::size_t index) {
            ++bound;
            static_cast<Cell*>(element)->SetLabel(std::to_wstring(index));
        });

    panel->Measure(nopeui::Size{400.0f, 320.0f});
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 320.0f});
    NOPEUI_CHECK(panel->RealizedCount() > 0);
    NOPEUI_CHECK(panel->RealizedCount() <= 12);
    NOPEUI_CHECK(created == static_cast<int>(panel->RealizedCount()));
    NOPEUI_CHECK(bound == created);
    const auto first_range = panel->VisibleRange();
    NOPEUI_CHECK(first_range.first == 0);
    NOPEUI_CHECK(first_range.second == 11);
    NOPEUI_CHECK(panel->ContainerFor(0) != nullptr);
    NOPEUI_CHECK(panel->Generator().IndexOf(panel->ContainerFor(0)) == 0);
    NOPEUI_CHECK(panel->HitTest(nopeui::Point{10.0f, 10.0f}) != nullptr);

    // Scrolling to row 100 must recycle the old containers, not make 100 more.
    panel->SetScrollOffset(3200.0f);
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 320.0f});
    const auto scrolled = panel->VisibleRange();
    NOPEUI_CHECK(scrolled.first == 99);
    NOPEUI_CHECK(scrolled.second == 111);
    NOPEUI_CHECK(panel->RealizedCount() <= 13);
    NOPEUI_CHECK(created <= 24);
    NOPEUI_CHECK(panel->ContainerFor(0) == nullptr);
    NOPEUI_CHECK(panel->ContainerFor(100) != nullptr);
    NOPEUI_CHECK(static_cast<Cell*>(panel->ContainerFor(100))->Label() == L"100");

    std::vector<nopeui::Element*> children;
    static_cast<nopeui::Element*>(panel.Get())->CollectChildren(children);
    NOPEUI_CHECK(children.size() == panel->RealizedCount());

    // Wheel input moves by three rows per notch and clamps at the ends.
    panel->SetScrollOffset(0.0f);
    panel->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 320.0f});
    nopeui::Element* base = panel.Get();
    NOPEUI_CHECK(base->OnWheel(-120));
    NOPEUI_CHECK(panel->ScrollOffset() == 96.0f);
    NOPEUI_CHECK(base->OnWheel(120));
    NOPEUI_CHECK(panel->ScrollOffset() == 0.0f);
    NOPEUI_CHECK(!base->OnWheel(120));

    std::size_t selected = nopeui::kNoItemIndex;
    panel->SetOnSelectionChanged([&](std::size_t index) { selected = index; });
    panel->SetSelectedIndex(5);
    NOPEUI_CHECK(selected == 5);
    NOPEUI_CHECK(panel->SelectedIndex() == 5);
    panel->SetItemCount(3);
    NOPEUI_CHECK(panel->SelectedIndex() == nopeui::kNoItemIndex);

    auto none = nopeui::VirtualizingPanel::Create();
    none->SetItemCount(0);
    none->Measure(nopeui::Size{400.0f, 320.0f});
    none->Arrange(nopeui::Rect{0.0f, 0.0f, 400.0f, 320.0f});
    NOPEUI_CHECK(none->RealizedCount() == 0);
    NOPEUI_CHECK(!static_cast<nopeui::Element*>(none.Get())->OnWheel(120));

    return 0;
}
