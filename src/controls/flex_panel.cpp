#include "nopeui/controls/flex_panel.h"

#include <algorithm>
#include <cmath>

#include "nopeui/base/geometry.h"
#include "nopeui/layout/attached.h"

namespace nopeui {

namespace {

const PropertyMetadata kFlexPanelProperties[] = {
    {L"Gap", PropertyValueType::Float, PropertyFlags::AffectsMeasure, PropertyValue(8.0f)},
    {L"Direction", PropertyValueType::Int, PropertyFlags::AffectsMeasure, PropertyValue(0)},
    {L"Wrap", PropertyValueType::Bool, PropertyFlags::AffectsMeasure, PropertyValue(false)},
};

}  // namespace

Ref<FlexPanel> FlexPanel::Create(float gap) noexcept {
    Ref<FlexPanel> panel(new FlexPanel());
    panel->gap_ = std::max(0.0f, gap);
    return panel;
}

void FlexPanel::Add(Ref<Element> child) noexcept {
    if (!child) {
        return;
    }
    child->SetParent(this);
    children_.push_back(std::move(child));
    InvalidateLayout();
}

void FlexPanel::SetDirection(FlexDirection direction) noexcept {
    if (direction_ == direction) {
        return;
    }
    direction_ = direction;
    InvalidateLayout();
}

void FlexPanel::SetGap(float gap) noexcept {
    const float value = std::max(0.0f, gap);
    if (gap_ == value) {
        return;
    }
    gap_ = value;
    InvalidateLayout();
}

void FlexPanel::SetWrap(bool wrap) noexcept {
    if (wrap_ == wrap) {
        return;
    }
    wrap_ = wrap;
    InvalidateLayout();
}

const PropertyMetadata* FlexPanel::ControlPropertyTable(std::size_t* count) const noexcept {
    if (count != nullptr) {
        *count = std::size(kFlexPanelProperties);
    }
    return kFlexPanelProperties;
}

bool FlexPanel::GetControlProperty(
    std::wstring_view name,
    PropertyValue* value) const noexcept {
    if (name == L"Gap") {
        *value = PropertyValue(gap_);
        return true;
    }
    if (name == L"Direction") {
        *value = PropertyValue(IsRow() ? 0 : 1);
        return true;
    }
    if (name == L"Wrap") {
        *value = PropertyValue(wrap_);
        return true;
    }
    return false;
}

bool FlexPanel::SetControlProperty(
    std::wstring_view name,
    const PropertyValue& value) noexcept {
    if (name == L"Gap") {
        float gap = 0.0f;
        if (!value.AsFloat(&gap)) {
            return false;
        }
        SetGap(gap);
        return true;
    }
    if (name == L"Direction") {
        int direction = 0;
        if (!value.AsInt(&direction)) {
            return false;
        }
        if (direction == 0) {
            SetDirection(FlexDirection::Row);
        } else if (direction == 1) {
            SetDirection(FlexDirection::Column);
        } else {
            return false;
        }
        return true;
    }
    if (name == L"Wrap") {
        bool wrap = false;
        if (!value.AsBool(&wrap)) {
            return false;
        }
        SetWrap(wrap);
        return true;
    }
    return false;
}

float FlexPanel::GrowOf(const Element& child) const noexcept {
    PropertyValue value;
    float grow = 0.0f;
    if (!child.GetAttachedProperty(FlexGrowProperty().name, &value) ||
        !value.AsFloat(&grow)) {
        return 0.0f;
    }
    return std::max(0.0f, grow);
}

float FlexPanel::ShrinkOf(const Element& child) const noexcept {
    PropertyValue value;
    float shrink = 1.0f;
    if (!child.GetAttachedProperty(FlexShrinkProperty().name, &value) ||
        !value.AsFloat(&shrink)) {
        return 1.0f;
    }
    return std::max(0.0f, shrink);
}

float FlexPanel::BasisOf(const Element& child) const noexcept {
    PropertyValue value;
    float basis = -1.0f;
    if (!child.GetAttachedProperty(FlexBasisProperty().name, &value) ||
        !value.AsFloat(&basis)) {
        return -1.0f;
    }
    return basis >= 0.0f ? basis : -1.0f;
}

float FlexPanel::BaseMainOf(const Element& child) const noexcept {
    const bool row = IsRow();
    float size = BasisOf(child);
    if (size < 0.0f) {
        const Size measured = child.DesiredSize();
        size = row ? measured.width : measured.height;
    }
    const float min_size = row ? child.MinWidth() : child.MinHeight();
    const float max_size = row ? child.MaxWidth() : child.MaxHeight();
    if (min_size > 0.0f) {
        size = std::max(size, min_size);
    }
    if (max_size > 0.0f) {
        size = std::min(size, max_size);
    }
    return std::max(0.0f, size);
}

std::vector<FlexPanel::Line> FlexPanel::BuildLines(float main_limit) noexcept {
    std::vector<Line> lines;
    for (const auto& child : children_) {
        const Size measured = child->DesiredSize();
        const bool row = IsRow();
        const float main = BaseMainOf(*child);
        const float cross = row ? measured.height : measured.width;
        if (lines.empty()) {
            lines.emplace_back();
        }
        Line& line = lines.back();
        const float grown_main = line.main + (line.items.empty() ? 0.0f : gap_) + main;
        if (wrap_ && !line.items.empty() && main_limit > 0.0f &&
            grown_main > main_limit + 0.01f) {
            lines.emplace_back();
            Line& next = lines.back();
            next.items.push_back(child.Get());
            next.main = main;
            next.cross = cross;
            continue;
        }
        line.items.push_back(child.Get());
        line.main = grown_main;
        line.cross = std::max(line.cross, cross);
    }
    return lines;
}

Size FlexPanel::MeasureOverride(Size available) noexcept {
    for (const auto& child : children_) {
        child->Measure(available);
    }
    std::vector<Line> lines = BuildLines(IsRow() ? available.width : available.height);
    float main_extent = 0.0f;
    float cross_extent = 0.0f;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        main_extent = std::max(main_extent, lines[index].main);
        cross_extent += lines[index].cross;
        if (index + 1 < lines.size()) {
            cross_extent += gap_;
        }
    }
    const float cross_limit = IsRow() ? available.height : available.width;
    const float clamped_cross = cross_limit > 0.0f
        ? std::min(cross_extent, cross_limit)
        : cross_extent;
    return IsRow() ? Size{main_extent, clamped_cross} : Size{clamped_cross, main_extent};
}

Size FlexPanel::ArrangeOverride(Size final_size) noexcept {
    const bool row = IsRow();
    const float main_limit = row ? final_size.width : final_size.height;
    std::vector<Line> lines = BuildLines(main_limit);
    const float full_cross = row ? final_size.height : final_size.width;
    float cross_offset = row ? bounds_.y : bounds_.x;
    for (const Line& line : lines) {
        // A single line stretches across the whole panel, like StackPanel; with
        // Wrap on each line keeps its own cross extent so lines stack.
        const float slot_cross = wrap_ ? line.cross : std::max(line.cross, full_cross);
        float total_grow = 0.0f;
        float total_shrink = 0.0f;
        for (const Element* item : line.items) {
            total_grow += GrowOf(*item);
            total_shrink += ShrinkOf(*item) * BaseMainOf(*item);
        }
        // Grow with the leftover space, shrink with the shortfall. The shrink
        // weights scale with the base size, so a wide child gives back more
        // than a narrow one instead of both losing the same number of DIP.
        const float leftover = main_limit - line.main;
        const float grow_share = leftover > 0.0f && total_grow > 0.0f
            ? leftover / total_grow
            : 0.0f;
        const float shrink_share = leftover < 0.0f && total_shrink > 0.0f
            ? leftover / total_shrink
            : 0.0f;
        float main_offset = row ? bounds_.x : bounds_.y;
        for (Element* item : line.items) {
            const float base_main = BaseMainOf(*item);
            float main_size = base_main + grow_share * GrowOf(*item) +
                shrink_share * ShrinkOf(*item) * base_main;
            main_size = std::max(0.0f, main_size);
            const bool sizes_differ = std::fabs(main_size - base_main) > 0.01f;
            if (row) {
                const Rect slot{main_offset, cross_offset, main_size, slot_cross};
                if (sizes_differ) {
                    item->ArrangeWithMainSize(slot, main_size, true);
                } else {
                    item->Arrange(slot);
                }
                main_offset += main_size + gap_;
            } else {
                const Rect slot{cross_offset, main_offset, slot_cross, main_size};
                if (sizes_differ) {
                    item->ArrangeWithMainSize(slot, main_size, false);
                } else {
                    item->Arrange(slot);
                }
                main_offset += main_size + gap_;
            }
        }
        cross_offset += line.cross + gap_;
    }
    return final_size;
}

void FlexPanel::PaintContent(ID2D1RenderTarget* target) noexcept {
    PushContentClip(target);
    for (const auto& child : children_) {
        child->Paint(target);
    }
    PopContentClip(target);
}

Element* FlexPanel::HitTestOverride(Point point) noexcept {
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        Element* hit = (*it)->HitTest(point);
        if (hit != nullptr) {
            return hit;
        }
    }
    return nullptr;
}

void FlexPanel::CollectFocusable(std::vector<Element*>& elements) noexcept {
    if (!IsEnabled() || !IsVisible()) {
        return;
    }
    for (const auto& child : children_) {
        child->CollectFocusable(elements);
    }
}

void FlexPanel::CollectChildren(std::vector<Element*>& elements) noexcept {
    if (!IsVisible()) {
        return;
    }
    for (const auto& child : children_) {
        elements.push_back(child.Get());
    }
}


bool FlexPanel::RemoveChild(Element* child) noexcept {
    if (child == nullptr) {
        return false;
    }
    for (auto it = children_.begin(); it != children_.end(); ++it) {
        if (it->Get() == child) {
            children_.erase(it);
            child->SetParent(nullptr);
            InvalidateLayout();
            return true;
        }
    }
    return false;
}

void FlexPanel::ClearChildren() noexcept {
    if (children_.empty()) {
        return;
    }
    for (auto& child : children_) {
        child->SetParent(nullptr);
    }
    children_.clear();
    InvalidateLayout();
}

bool FlexPanel::InsertChild(std::size_t index, Ref<Element> child) noexcept {
    if (!child || index > children_.size()) {
        return false;
    }
    child->SetParent(this);
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index),
                     std::move(child));
    InvalidateLayout();
    return true;
}}  // namespace nopeui
