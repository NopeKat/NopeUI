#ifndef NOPEUI_CONTROLS_VIRTUALIZING_PANEL_H_
#define NOPEUI_CONTROLS_VIRTUALIZING_PANEL_H_

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/controls/virtual_scroll_host.h"
#include "nopeui/layout/element.h"

namespace nopeui {

inline constexpr std::size_t kNoItemIndex =
    (std::numeric_limits<std::size_t>::max)();

// Visible row range for a fixed-height list. The formula is the one the
// text-list benchmark uses: map the viewport edges plus scroll into row
// indices, then clamp to the item count. Overscan keeps a spare row painted
// on each side so a small scroll does not flash blank content.
inline std::pair<std::size_t, std::size_t> VisibleIndexRange(
    float viewport_height,
    float scroll_offset,
    float item_height,
    std::size_t item_count,
    std::size_t overscan = 1) noexcept {
    if (item_count == 0 || item_height <= 0.0f || viewport_height <= 0.0f) {
        return {kNoItemIndex, kNoItemIndex};
    }
    const float top = scroll_offset - static_cast<float>(overscan) * item_height;
    const float bottom = scroll_offset + viewport_height +
                         static_cast<float>(overscan) * item_height;
    const float first = top > 0.0f ? top / item_height : 0.0f;
    const float last = bottom / item_height;
    const std::size_t begin = static_cast<std::size_t>(first);
    const std::size_t end = (std::min)(
        item_count - 1,
        static_cast<std::size_t>(last > 0.0f ? last : 0.0f));
    if (begin > end) {
        return {kNoItemIndex, kNoItemIndex};
    }
    return {begin, end};
}

// Maps data indices to element containers and recycles them. A factory makes
// a new container and a binder fills it for one index; neither needs to know
// which rows are currently on screen.
class ItemContainerGenerator {
public:
    using Factory = std::function<Ref<Element>()>;
    using Binder = std::function<void(Element*, std::size_t)>;

    void Configure(Factory factory, Binder binder) noexcept {
        factory_ = std::move(factory);
        binder_ = std::move(binder);
    }

    Element* Realize(std::size_t index) noexcept {
        if (!factory_ || !binder_) {
            return nullptr;
        }
        const auto found = active_.find(index);
        if (found != active_.end()) {
            return found->second.Get();
        }
        Ref<Element> container;
        if (!pool_.empty()) {
            container = std::move(pool_.back());
            pool_.pop_back();
        } else {
            container = factory_();
            if (!container) {
                return nullptr;
            }
        }
        Element* result = container.Get();
        binder_(result, index);
        active_.emplace(index, std::move(container));
        return result;
    }

    void Recycle(std::size_t index) noexcept {
        const auto found = active_.find(index);
        if (found == active_.end()) {
            return;
        }
        pool_.push_back(std::move(found->second));
        active_.erase(found);
    }

    void RecycleOutside(std::size_t first, std::size_t last) noexcept {
        for (auto entry = active_.begin(); entry != active_.end();) {
            if (entry->first < first || entry->first > last) {
                pool_.push_back(std::move(entry->second));
                entry = active_.erase(entry);
            } else {
                ++entry;
            }
        }
    }

    Element* ContainerFor(std::size_t index) const noexcept {
        const auto found = active_.find(index);
        return found == active_.end() ? nullptr : found->second.Get();
    }

    std::size_t IndexOf(const Element* container) const noexcept {
        for (const auto& entry : active_) {
            if (entry.second.Get() == container) {
                return entry.first;
            }
        }
        return kNoItemIndex;
    }

    std::size_t RealizedCount() const noexcept {
        return active_.size();
    }
    std::size_t PooledCount() const noexcept {
        return pool_.size();
    }
    // Moves every live container back to the pool, so the next realize pass
    // rebinds all of them. Used when the data is reordered in place.
    void RecycleAll() noexcept {
        for (auto& entry : active_) {
            pool_.push_back(std::move(entry.second));
        }
        active_.clear();
    }

    void Clear() noexcept {
        active_.clear();
        pool_.clear();
    }

private:
    Factory factory_;
    Binder binder_;
    std::unordered_map<std::size_t, Ref<Element>> active_;
    std::vector<Ref<Element>> pool_;
};

// Fixed-height list that realizes and recycles only the rows near the
// viewport. It owns its vertical scroll offset so it can be used on its own;
// a later ListBox or ListView can host it and bind selection on top.
class VirtualizingPanel : public Element, public VirtualScrollHost {
public:
    static Ref<VirtualizingPanel> Create() noexcept;

    // External mode lets a ScrollViewer own the offset and the wheel; the
    // panel then reports the full extent height and realizes rows against the
    // viewport supplied by its host.
    void SetExternalScroll(bool external) noexcept {
        external_scroll_ = external;
        InvalidateLayout();
    }
    bool ExternalScroll() const noexcept {
        return external_scroll_;
    }
    bool HandlesOwnScroll() const noexcept override {
        return !external_scroll_;
    }
    void SetExternalViewport(
        Size viewport,
        float offset_x,
        float offset_y) noexcept override;

    void SetItemCount(std::size_t count) noexcept;
    std::size_t ItemCount() const noexcept {
        return item_count_;
    }
    // Width the rows want when it is wider than the viewport, which turns on
    // the host's horizontal scrollbar. Zero keeps the viewport width.
    void SetContentWidth(float width) noexcept {
        content_width_ = width > 0.0f ? width : 0.0f;
    }
    float ContentWidth() const noexcept {
        return content_width_;
    }
    // Rebinds every live container after the data was reordered in place.
    void RefreshItems() noexcept;
    void SetItemHeight(float height) noexcept;
    float ItemHeight() const noexcept {
        return item_height_;
    }
    void SetOverscan(std::size_t rows) noexcept {
        overscan_ = rows;
    }
    std::size_t Overscan() const noexcept {
        return overscan_;
    }

    ItemContainerGenerator& Generator() noexcept {
        return generator_;
    }
    const ItemContainerGenerator& Generator() const noexcept {
        return generator_;
    }

    void SetScrollOffset(float offset) noexcept;
    float ScrollOffset() const noexcept {
        return scroll_offset_;
    }
    float MaxScrollOffset() const noexcept;
    std::pair<std::size_t, std::size_t> VisibleRange() const noexcept;
    std::size_t RealizedCount() const noexcept {
        return generator_.RealizedCount();
    }
    Element* ContainerFor(std::size_t index) const noexcept {
        return generator_.ContainerFor(index);
    }

    std::size_t SelectedIndex() const noexcept {
        return selected_;
    }
    void SetSelectedIndex(std::size_t index) noexcept;
    void SetOnSelectionChanged(std::function<void(std::size_t)> handler) {
        selection_changed_ = std::move(handler);
    }

    std::wstring_view TypeName() const noexcept override {
        return L"VirtualizingPanel";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    Element* HitTestOverride(Point point) noexcept override;
    void CollectChildren(std::vector<Element*>& elements) noexcept override;
    void CollectFocusable(std::vector<Element*>& elements) noexcept override;
    bool OnWheel(int delta) noexcept override;
    void OnPointerDown(Point point) noexcept override;

private:
    VirtualizingPanel() noexcept = default;

    void RealizeVisible() noexcept;
    float ViewportHeight() const noexcept;

    ItemContainerGenerator generator_;
    std::function<void(std::size_t)> selection_changed_;
    std::size_t item_count_ = 0;
    std::size_t selected_ = kNoItemIndex;
    std::size_t overscan_ = 1;
    float item_height_ = 32.0f;
    float scroll_offset_ = 0.0f;
    float scroll_offset_x_ = 0.0f;
    float content_width_ = 0.0f;
    Size external_viewport_{};
    bool external_scroll_ = false;
    std::pair<std::size_t, std::size_t> visible_{kNoItemIndex, kNoItemIndex};
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_VIRTUALIZING_PANEL_H_
