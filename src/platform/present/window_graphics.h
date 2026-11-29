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

    void SetDpi(float dpi) noexcept;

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

    void SetSoftwareRender(bool enabled) noexcept;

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

    void SetContent(Element* content) noexcept;

    void RefreshComposition() noexcept;

    void SetPalette(const graphics::ScenePalette& palette) noexcept;

    void DrawSoftwareScene(const RECT* update_ptr, const D2D1_RECT_F& background_rect) noexcept;

    bool EnsureSoftwareSurface(int width, int height) noexcept;

    void SetFlipModel(bool enabled) noexcept;

    Result<void> Resize(int width, int height, bool exact = false) noexcept;

    void Render(const RECT* dirty_rect = nullptr, bool force_commit = false) noexcept;

    bool Present() noexcept;

    void SetDiagnosticLoad(         std::uint32_t rectangles,         std::uint32_t text_runs,         bool virtual_list) noexcept;

    void SetDiagnosticScroll(float offset) noexcept;

    void SetDiagnosticTextList(         std::span<const std::wstring> rows,         float row_height,         bool cache_layouts) noexcept;

    void SetDiagnosticAsyncSurfaces(int count) noexcept;

    int DiagnosticAsyncSurfaceCount() const noexcept {
        return surface_count_;
    }

    bool IsFlipModel() const noexcept {
        return flip_model_;
    }

    ComPtr<IDWriteTextLayout> DiagnosticLayout(std::uint32_t row) noexcept;

    void SetCommitThrottle(bool enabled) noexcept;

    void UpdateCommitInterval() noexcept;

    void SetAsyncCommit(bool enabled) noexcept;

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

    void WaitForSurface(int index) noexcept;

    void PrepareForResize() noexcept;

    HRESULT EnsureSurfaceSize(int index) noexcept;

    void WaitForAllCommits() noexcept;

    void DropQueuedCommits() noexcept;

    void QueueCommit(         int index,         std::uint64_t sequence,         std::chrono::steady_clock::time_point submit_time,         LONGLONG submit_qpc) noexcept;

    void CommitThreadMain() noexcept;

    void StopCommitThread() noexcept;

    bool CommitDue() const noexcept;

    void ScheduleCommit() noexcept;

    void CancelCommitTimer() noexcept;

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
