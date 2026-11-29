#include "window_graphics.h"

namespace nopeui {

// Setters for the knobs the window and the diagnostics drive.

// SetDpi
void WindowGraphics::SetDpi(float dpi) noexcept {
        if (dpi <= 0.0f) {
            return;
        }
        if (std::abs(dpi - dpi_) < 0.5f) {
            return;
        }
        dpi_ = dpi;
        if (d2d_context_ != nullptr) {
            d2d_context_->SetDpi(dpi_, dpi_);
        }
        for (auto& state : surfaces_) {
            state.target_bitmap.Reset();
        }
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
        }
        target_bound_index_ = -1;
        software_bitmap_.Reset();
        software_surface_.reset();
        software_painter_.reset();
        if (pixel_width_ > 0 && pixel_height_ > 0) {
            content_width_ = DipExtent(pixel_width_);
            content_height_ = DipExtent(pixel_height_);
        }
        full_redraw_required_ = true;
}

// SetSoftwareRender
void WindowGraphics::SetSoftwareRender(bool enabled) noexcept {
        if (software_render_ == enabled) {
            return;
        }
        software_render_ = enabled;
        software_bitmap_.Reset();
        full_redraw_required_ = true;
        Render(nullptr, true);
}

// SetContent
void WindowGraphics::SetContent(Element* content) noexcept {
        content_ = content;
}

// RefreshComposition
void WindowGraphics::RefreshComposition() noexcept {
        if (visual_ == nullptr || dcomp_device_ == nullptr) {
            return;
        }
        if (flip_model_) {
            if (swap_chain_ != nullptr) {
                visual_->SetContent(swap_chain_.Get());
            }
        } else if (surfaces_[draw_index_].surface != nullptr) {
            visual_->SetContent(surfaces_[draw_index_].surface.Get());
        }
        dcomp_device_->Commit();
}

// SetPalette
void WindowGraphics::SetPalette(const graphics::ScenePalette& palette) noexcept {
        palette_ = palette;
        scene_painter_.reset();
        auto painter = graphics::ScenePainter::Create(d2d_context_.Get(), palette_);
        if (painter.ok()) {
            scene_painter_ = std::move(painter.value());
        }
        software_painter_.reset();
        software_bitmap_.Reset();
        full_redraw_required_ = true;
}

// SetFlipModel
void WindowGraphics::SetFlipModel(bool enabled) noexcept {
        if (flip_model_ == enabled) {
            return;
        }
        if (enabled) {
            if (async_commit_) {
                WaitForAllCommits();
                async_commit_ = false;
            }
            for (auto& state : surfaces_) {
                state.surface.Reset();
                state.target_bitmap.Reset();
                state.width = 0;
                state.height = 0;
            }
            surface_count_ = 0;
            target_bound_index_ = -1;
            const int width = PixelWidth();
            const int height = PixelHeight();
            auto created = CreateFlipSwapChain(width, height);
            flip_model_ = created.ok();
            if (flip_model_) {
                dcomp_device_->Commit();
            }
            return;
        }

        if (swap_chain_ != nullptr) {
            visual_->SetContent(nullptr);
            dcomp_device_->Commit();
            swap_chain_.Reset();
        }
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
            state.width = 0;
            state.height = 0;
        }
        target_bound_index_ = -1;
        flip_model_ = false;
        const int width = PixelWidth();
        const int height = PixelHeight();
        Resize(width, height, true);
}

// SetDiagnosticLoad
void WindowGraphics::SetDiagnosticLoad(         std::uint32_t rectangles,         std::uint32_t text_runs,         bool virtual_list) noexcept {
        diagnostic_rectangles_ = rectangles;
        diagnostic_text_runs_ = text_runs;
        diagnostic_virtual_list_ = virtual_list;
        full_redraw_required_ = true;
}

// SetDiagnosticScroll
void WindowGraphics::SetDiagnosticScroll(float offset) noexcept {
        diagnostic_scroll_ = offset;
        full_redraw_required_ = true;
}

// SetDiagnosticTextList
void WindowGraphics::SetDiagnosticTextList(         std::span<const std::wstring> rows,         float row_height,         bool cache_layouts) noexcept {
        diagnostic_text_rows_.assign(rows.begin(), rows.end());
        diagnostic_row_height_ = row_height;
        diagnostic_cache_layouts_ = cache_layouts;
        diagnostic_layout_cache_.clear();
        diagnostic_rectangles_ = 0;
        diagnostic_text_runs_ = 0;
        diagnostic_virtual_list_ = true;
        full_redraw_required_ = true;
}

// SetDiagnosticAsyncSurfaces
void WindowGraphics::SetDiagnosticAsyncSurfaces(int count) noexcept {
        if (count < kMinAsyncSurfaces || count > kMaxAsyncSurfaces) {
            forced_surface_count_ = 0;
        } else {
            forced_surface_count_ = count;
        }
        if (async_commit_) {
            const int content_width = PixelWidth();
            const int content_height = PixelHeight();
            Resize(content_width, content_height, true);
        }
}

// DiagnosticLayout
ComPtr<IDWriteTextLayout> WindowGraphics::DiagnosticLayout(std::uint32_t row) noexcept {
        if (row >= diagnostic_text_rows_.size()) {
            return nullptr;
        }
        if (diagnostic_cache_layouts_) {
            const auto found = diagnostic_layout_cache_.find(row);
            if (found != diagnostic_layout_cache_.end()) {
                return found->second;
            }
        }

        ComPtr<IDWriteTextLayout> layout;
        const auto& text = diagnostic_text_rows_[row];
        HRESULT result = dwrite_factory_->CreateTextLayout(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            text_format_.Get(),
            800.0f,
            diagnostic_row_height_,
            layout.GetAddressOf());
        if (FAILED(result)) {
            return nullptr;
        }
        if (diagnostic_cache_layouts_) {
            if (diagnostic_layout_cache_.size() >= 512) {
                diagnostic_layout_cache_.erase(diagnostic_layout_cache_.begin());
            }
            diagnostic_layout_cache_.emplace(row, layout);
        }
        return layout;
}

}  // namespace nopeui
