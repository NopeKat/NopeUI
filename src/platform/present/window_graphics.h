#ifndef NOPEUI_PLATFORM_PRESENT_WINDOW_GRAPHICS_H_
#define NOPEUI_PLATFORM_PRESENT_WINDOW_GRAPHICS_H_

#include "nopeui/platform/window.h"

#include <Windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nopeui/base/error.h"
#include "nopeui/base/result.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/scene.h"
#include "nopeui/layout/element.h"
#include "detail.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

class WindowGraphics {
public:
    static Result<std::unique_ptr<WindowGraphics>> Create(HWND hwnd, int width, int height) {
        std::unique_ptr<WindowGraphics> graphics(new WindowGraphics());
        auto initialized = graphics->Initialize(hwnd, width, height);
        if (!initialized.ok()) {
            return Result<std::unique_ptr<WindowGraphics>>::Fail(initialized.error());
        }
        return Result<std::unique_ptr<WindowGraphics>>::Ok(std::move(graphics));
    }

    ~WindowGraphics() {
        StopCommitThread();
        ReleaseSurface();
        if (visual_ != nullptr) {
            visual_->SetContent(nullptr);
        }
    }

    static int AllocationExtent(int value) noexcept {
        const int slack = value <= 2048 ? value / 3 : 256;
        return value + slack;
    }

    // Drawing happens in DIPs; surfaces and DXGI update rects are in pixels.
    float DpiScale() const noexcept {
        return dpi_ / 96.0f;
    }

    void SetDpi(float dpi) noexcept {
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

    int PixelWidth() const noexcept {
        return pixel_width_ > 0 ? pixel_width_ : surface_width_;
    }

    int PixelHeight() const noexcept {
        return pixel_height_ > 0 ? pixel_height_ : surface_height_;
    }

    int DipExtent(int pixels) const noexcept {
        return static_cast<int>(
            std::lround(static_cast<double>(pixels) * 96.0 / static_cast<double>(dpi_)));
    }

    int SurfaceCountFor(int width, int height) const noexcept {
        if (forced_surface_count_ > 0) {
            return forced_surface_count_;
        }
        constexpr std::uint64_t triple_limit =
            static_cast<std::uint64_t>(2560) * static_cast<std::uint64_t>(1600);
        const std::uint64_t area =
            static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
        return area <= triple_limit ? kMaxAsyncSurfaces : kMinAsyncSurfaces;
    }

    Result<void> CreateFlipSwapChain(int width, int height) noexcept;

    void SetSoftwareRender(bool enabled) noexcept {
        if (software_render_ == enabled) {
            return;
        }
        software_render_ = enabled;
        software_bitmap_.Reset();
        full_redraw_required_ = true;
        Render(nullptr, true);
    }

    bool IsSoftwareRender() const noexcept {
        return software_render_;
    }

    bool TakeDeviceLost() noexcept {
        const bool lost = device_lost_;
        device_lost_ = false;
        return lost;
    }

    // True when the last Render() returned before drawing because the
    // compositor still held its frames; the caller has to ask for a redraw.
    bool TakeFrameDropped() noexcept {
        return std::exchange(frame_dropped_, false);
    }

    void SetContent(Element* content) noexcept {
        content_ = content;
    }

    void RefreshComposition() noexcept {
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

    void SetPalette(const graphics::ScenePalette& palette) noexcept {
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

    void DrawSoftwareScene(const RECT* update_ptr, const D2D1_RECT_F& background_rect) noexcept;

    bool EnsureSoftwareSurface(int width, int height) noexcept;

    void SetFlipModel(bool enabled) noexcept {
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

    Result<void> Resize(int width, int height, bool exact = false) noexcept;

    void Render(const RECT* dirty_rect = nullptr, bool force_commit = false) noexcept;

    bool Present() noexcept;

    void SetDiagnosticLoad(
        std::uint32_t rectangles,
        std::uint32_t text_runs,
        bool virtual_list) noexcept {
        diagnostic_rectangles_ = rectangles;
        diagnostic_text_runs_ = text_runs;
        diagnostic_virtual_list_ = virtual_list;
        full_redraw_required_ = true;
    }

    void SetDiagnosticScroll(float offset) noexcept {
        diagnostic_scroll_ = offset;
        full_redraw_required_ = true;
    }

    void SetDiagnosticTextList(
        std::span<const std::wstring> rows,
        float row_height,
        bool cache_layouts) noexcept {
        diagnostic_text_rows_.assign(rows.begin(), rows.end());
        diagnostic_row_height_ = row_height;
        diagnostic_cache_layouts_ = cache_layouts;
        diagnostic_layout_cache_.clear();
        diagnostic_rectangles_ = 0;
        diagnostic_text_runs_ = 0;
        diagnostic_virtual_list_ = true;
        full_redraw_required_ = true;
    }

    void SetDiagnosticAsyncSurfaces(int count) noexcept {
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

    int DiagnosticAsyncSurfaceCount() const noexcept {
        return surface_count_;
    }

    bool IsFlipModel() const noexcept {
        return flip_model_;
    }

    ComPtr<IDWriteTextLayout> DiagnosticLayout(std::uint32_t row) noexcept {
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

    void SetCommitThrottle(bool enabled) noexcept {
        throttle_commits_ = enabled;
        if (!enabled) {
            Present();
        }
    }

    void UpdateCommitInterval() noexcept {
        commit_interval_ms_ = QueryRefreshIntervalMilliseconds(hwnd_);
    }

    void SetAsyncCommit(bool enabled) noexcept {
        if (enabled == async_commit_) {
            return;
        }
        if (enabled && flip_model_) {
            return;
        }

        if (enabled) {
            async_commit_ = true;
            const int content_width = PixelWidth();
            const int content_height = PixelHeight();
            auto resized = Resize(content_width, content_height, true);
            if (!resized.ok() || surface_count_ < async_surface_count_) {
                async_commit_ = false;
                draw_index_ = 0;
                return;
            }
            if (!commit_thread_.joinable()) {
                commit_thread_ = std::thread([this] { CommitThreadMain(); });
            }
            draw_index_ = 1;
            full_redraw_required_ = true;
            return;
        }

        WaitForAllCommits();
        async_commit_ = false;
        draw_index_ = 0;
        const int content_width = PixelWidth();
        const int content_height = PixelHeight();
        Resize(content_width, content_height, true);
        full_redraw_required_ = true;
    }

    double LastFrameMilliseconds() const noexcept {
        return last_frame_ms_;
    }

    FrameTimings LastFrameTimings() const noexcept {
        return last_timings_;
    }

    FrameLatency LastPresentedFrame() const noexcept {
        std::lock_guard<std::mutex> lock(commit_mutex_);
        return last_latency_;
    }

    CommitQueueStats AsyncCommitStats() const noexcept {
        std::lock_guard<std::mutex> lock(commit_mutex_);
        return queue_stats_;
    }

    bool IsAsyncCommitEnabled() const noexcept {
        return async_commit_;
    }

    std::uint64_t FrameCount() const noexcept {
        return frame_count_.load(std::memory_order_relaxed);
    }

    std::uint64_t CommitCount() const noexcept {
        return commit_count_;
    }

private:
    WindowGraphics() = default;

    struct SurfaceState {
        ComPtr<IDCompositionVirtualSurface> surface;
        ComPtr<ID2D1Bitmap1> target_bitmap;
        int width = 0;
        int height = 0;
    };

    struct CommitJob {
        int surface_index = 0;
        std::uint64_t sequence = 0;
        std::chrono::steady_clock::time_point submit_time{};
        LONGLONG submit_qpc = 0;
    };

    void WaitForSurface(int index) noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        if (!surface_busy_[index]) {
            return;
        }

        const auto wait_start = std::chrono::steady_clock::now();
        commit_cv_.wait(lock, [this, index] {
            return !surface_busy_[index];
        });
        ++queue_stats_.waits;
        queue_stats_.total_wait_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - wait_start).count();
    }

    void PrepareForResize() noexcept {
        DropQueuedCommits();
        std::unique_lock<std::mutex> lock(commit_mutex_);
        commit_cv_.wait(lock, [this] {
            return commit_in_flight_ < 0;
        });
    }

    HRESULT EnsureSurfaceSize(int index) noexcept {
        auto& state = surfaces_[index];
        if (state.surface == nullptr || (state.width == surface_width_ && state.height == surface_height_)) {
            return S_OK;
        }
        HRESULT result =
            state.surface->Resize(static_cast<UINT>(surface_width_), static_cast<UINT>(surface_height_));
        if (FAILED(result)) {
            return result;
        }
        state.width = surface_width_;
        state.height = surface_height_;
        state.target_bitmap.Reset();
        target_bound_index_ = -1;
        return S_OK;
    }

    void WaitForAllCommits() noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        commit_cv_.wait(lock, [this] {
            for (int index = 0; index < kMaxAsyncSurfaces; ++index) {
                if (surface_busy_[index]) {
                    return false;
                }
            }
            return commit_in_flight_ < 0;
        });
    }

    void DropQueuedCommits() noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        while (!commit_queue_.empty()) {
            const auto job = commit_queue_.front();
            commit_queue_.pop_front();
            surface_busy_[job.surface_index] = false;
            ++queue_stats_.dropped;
        }
        commit_cv_.notify_all();
    }

    void QueueCommit(
        int index,
        std::uint64_t sequence,
        std::chrono::steady_clock::time_point submit_time,
        LONGLONG submit_qpc) noexcept {
        std::lock_guard<std::mutex> lock(commit_mutex_);
        if (commit_queue_.size() >= kMaxQueuedCommits) {
            const auto dropped = commit_queue_.front();
            commit_queue_.pop_front();
            surface_busy_[dropped.surface_index] = false;
            ++queue_stats_.dropped;
        }
        surface_busy_[index] = true;
        commit_queue_.push_back(CommitJob{index, sequence, submit_time, submit_qpc});
        queue_stats_.submitted++;
        queue_stats_.max_depth = std::max(
            queue_stats_.max_depth,
            static_cast<std::uint32_t>(commit_queue_.size()));
        commit_cv_.notify_one();
    }

    void CommitThreadMain() noexcept;

    void StopCommitThread() noexcept {
        if (!commit_thread_.joinable()) {
            return;
        }

        {
            std::lock_guard<std::mutex> lock(commit_mutex_);
            commit_running_ = false;
        }
        commit_cv_.notify_all();
        commit_thread_.join();
    }

    bool CommitDue() const noexcept {
        if (!throttle_commits_) {
            return true;
        }
        if (last_commit_time_ == std::chrono::steady_clock::time_point{}) {
            return true;
        }
        const auto interval =
            std::chrono::duration<double, std::milli>(commit_interval_ms_ * 0.95);
        return std::chrono::steady_clock::now() - last_commit_time_ >= interval;
    }

    void ScheduleCommit() noexcept {
        if (commit_timer_active_ || hwnd_ == nullptr) {
            return;
        }
        const UINT interval = static_cast<UINT>(std::ceil(commit_interval_ms_));
        commit_timer_active_ =
            SetTimer(hwnd_, kCommitTimerId, interval, nullptr) != 0;
    }

    void CancelCommitTimer() noexcept {
        if (commit_timer_active_ && hwnd_ != nullptr) {
            KillTimer(hwnd_, kCommitTimerId);
        }
        commit_timer_active_ = false;
    }

    Result<void> Initialize(HWND hwnd, int width, int height);

    void ReleaseSurface() noexcept;

    ComPtr<ID3D11Device> d3d_device_;
    ComPtr<IDXGIDevice> dxgi_device_;
    ComPtr<IDCompositionDevice> dcomp_device_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> visual_;
    SurfaceState surfaces_[kMaxAsyncSurfaces];
    ComPtr<IDXGISwapChain1> swap_chain_;
    // Owned by the swap chain; only the handle has to be closed here.
    HANDLE frame_latency_waitable_ = nullptr;
    SurfaceState flip_states_[kFlipTargetCount];
    bool first_flip_present_ = true;
    bool flip_model_ = false;
    ComPtr<ID2D1Factory1> d2d_factory_;
    ComPtr<ID2D1Device> d2d_device_;
    ComPtr<ID2D1DeviceContext> d2d_context_;
    std::unique_ptr<graphics::ScenePainter> scene_painter_;
    graphics::ScenePalette palette_ = graphics::LightPalette();
    std::unique_ptr<graphics::OffscreenSurface> software_surface_;
    std::unique_ptr<graphics::ScenePainter> software_painter_;
    ComPtr<ID2D1Bitmap1> software_bitmap_;
    Element* content_ = nullptr;
    bool software_render_ = false;
    ComPtr<IDWriteFactory> dwrite_factory_;
    ComPtr<IDWriteTextFormat> text_format_;
    ComPtr<IDWriteTextLayout> text_layout_;
    ComPtr<ID2D1SolidColorBrush> text_brush_;
    ComPtr<ID2D1Bitmap> text_bitmap_;
    ComPtr<ID2D1SolidColorBrush> accent_brush_;
    std::uint32_t diagnostic_rectangles_ = 0;
    std::uint32_t diagnostic_text_runs_ = 0;
    bool diagnostic_virtual_list_ = false;
    float diagnostic_scroll_ = 0.0f;
    std::vector<std::wstring> diagnostic_text_rows_;
    float diagnostic_row_height_ = 32.0f;
    bool diagnostic_cache_layouts_ = false;
    std::unordered_map<std::uint32_t, ComPtr<IDWriteTextLayout>> diagnostic_layout_cache_;
    bool device_lost_ = false;
    HWND hwnd_ = nullptr;
    int surface_width_ = 0;
    int surface_height_ = 0;
    int content_width_ = 0;
    int content_height_ = 0;
    int pixel_width_ = 0;
    int pixel_height_ = 0;
    float dpi_ = 96.0f;
    int surface_count_ = 0;
    int async_surface_count_ = kMinAsyncSurfaces;
    int forced_surface_count_ = 0;
    int draw_index_ = 0;
    int pending_surface_index_ = -1;
    int target_bound_index_ = -1;
    std::uint64_t frame_sequence_ = 0;
    std::uint64_t pending_sequence_ = 0;
    std::chrono::steady_clock::time_point pending_submit_time_{};
    LONGLONG pending_submit_qpc_ = 0;
    double commit_interval_ms_ = 1000.0 / 120.0;
    double last_frame_ms_ = 0.0;
    double last_commit_ms_ = 0.0;
    FrameTimings last_timings_{};
    FrameLatency last_latency_{};
    CommitQueueStats queue_stats_{};
    std::chrono::steady_clock::time_point last_commit_time_{};
    std::atomic<std::uint64_t> frame_count_{0};
    std::atomic<std::uint64_t> commit_count_{0};
    bool throttle_commits_ = true;
    bool commit_pending_ = false;
    bool commit_timer_active_ = false;
    bool async_commit_ = false;
    bool commit_running_ = true;
    bool full_redraw_required_ = false;
    bool frame_dropped_ = false;
    bool surface_busy_[kMaxAsyncSurfaces] = {};
    int commit_in_flight_ = -1;
    std::deque<CommitJob> commit_queue_;
    std::thread commit_thread_;
    mutable std::mutex commit_mutex_;
    std::condition_variable commit_cv_;
};

}  // namespace nopeui

#endif
