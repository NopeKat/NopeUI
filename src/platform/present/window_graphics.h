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

    Result<void> CreateFlipSwapChain(int width, int height) noexcept {
        if (swap_chain_ != nullptr) {
            if (d2d_context_ != nullptr) {
                d2d_context_->SetTarget(nullptr);
            }
            for (auto& state : flip_states_) {
                state.target_bitmap.Reset();
            }
            target_bound_index_ = -1;
            // The chain was created with the waitable-object flag, and
            // ResizeBuffers rejects a flag set that does not match creation.
            HRESULT result = swap_chain_->ResizeBuffers(
                0,
                static_cast<UINT>(width),
                static_cast<UINT>(height),
                DXGI_FORMAT_UNKNOWN,
                DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("ResizeBuffers", result)});
            }
        } else {
            ComPtr<IDXGIAdapter> adapter;
            HRESULT result = dxgi_device_->GetAdapter(adapter.GetAddressOf());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("GetAdapter", result)});
            }
            ComPtr<IDXGIFactory2> factory;
            result = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("GetParent", result)});
            }
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Width = static_cast<UINT>(width);
            desc.Height = static_cast<UINT>(height);
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = kFlipBufferCount;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
            result = factory->CreateSwapChainForComposition(
                d3d_device_.Get(), &desc, nullptr, swap_chain_.GetAddressOf());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("CreateSwapChainForComposition", result)});
            }
            result = visual_->SetContent(swap_chain_.Get());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("SetContent(swap chain)", result)});
            }
            ComPtr<IDXGISwapChain2> swap_chain2;
            if (SUCCEEDED(swap_chain_->QueryInterface(IID_PPV_ARGS(swap_chain2.GetAddressOf())))) {
                if (FAILED(swap_chain2->SetMaximumFrameLatency(kFlipMaxFrameLatency))) {
                    swap_chain2->SetMaximumFrameLatency(1);
                }
                frame_latency_waitable_ = swap_chain2->GetFrameLatencyWaitableObject();
            }
        }
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
            state.width = width;
            state.height = height;
        }
        first_flip_present_ = true;
        full_redraw_required_ = true;
        return Result<void>::Ok();
    }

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

    void DrawSoftwareScene(const RECT* update_ptr, const D2D1_RECT_F& background_rect) noexcept {
        if (!EnsureSoftwareSurface(PixelWidth(), PixelHeight())) {
            return;
        }
        auto* surface = software_surface_.get();
        if (software_painter_ == nullptr) {
            return;
        }
        if (!surface->BeginDraw().ok()) {
            return;
        }
        const auto painted = software_painter_->Paint(
            static_cast<float>(content_width_),
            static_cast<float>(content_height_),
            background_rect.left,
            background_rect.top,
            background_rect.right,
            background_rect.bottom);
        if (content_ != nullptr) {
            content_->Paint(surface->Target());
        }
        if (!surface->EndDraw().ok() || !painted.ok()) {
            return;
        }

        if (software_bitmap_ == nullptr) {
            const HRESULT result = d2d_context_->CreateBitmapFromWicBitmap(
                surface->WicBitmap(),
                nullptr,
                software_bitmap_.GetAddressOf());
            if (FAILED(result)) {
                return;
            }
        }

        if (update_ptr != nullptr) {
            d2d_context_->PushAxisAlignedClip(background_rect, D2D1_ANTIALIAS_MODE_ALIASED);
        }
        d2d_context_->DrawBitmap(
            software_bitmap_.Get(),
            D2D1::RectF(
                0.0f,
                0.0f,
                static_cast<float>(content_width_),
                static_cast<float>(content_height_)),
            1.0f,
            D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        if (update_ptr != nullptr) {
            d2d_context_->PopAxisAlignedClip();
        }
    }

    bool EnsureSoftwareSurface(int width, int height) noexcept {
        if (width <= 0 || height <= 0) {
            return false;
        }
        if (software_surface_ == nullptr ||
            software_surface_->Width() != width ||
            software_surface_->Height() != height) {
            auto created = graphics::OffscreenSurface::Create(width, height, dpi_);
            if (!created.ok()) {
                software_surface_.reset();
                software_painter_.reset();
                software_bitmap_.Reset();
                return false;
            }
            software_surface_ = std::move(created.value());
            software_painter_.reset();
            software_bitmap_.Reset();
        }
        if (software_painter_ == nullptr) {
            auto painter = graphics::ScenePainter::Create(
                software_surface_->Target(),
                palette_);
            if (!painter.ok()) {
                software_surface_.reset();
                software_painter_.reset();
                software_bitmap_.Reset();
                return false;
            }
            software_painter_ = std::move(painter.value());
        }
        return true;
    }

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

    Result<void> Resize(int width, int height, bool exact = false) noexcept {
        if (width <= 0 || height <= 0) {
            return Result<void>::Ok();
        }
        pixel_width_ = width;
        pixel_height_ = height;

        if (flip_model_) {
            auto resized = CreateFlipSwapChain(width, height);
            if (!resized.ok()) {
                return resized;
            }
            content_width_ = DipExtent(width);
            content_height_ = DipExtent(height);
            surface_width_ = width;
            surface_height_ = height;
            return Result<void>::Ok();
        }

        const int target_width =
            exact ? width : (surface_width_ >= width ? surface_width_ : AllocationExtent(width));
        const int target_height =
            exact ? height : (surface_height_ >= height ? surface_height_ : AllocationExtent(height));

        const int async_surfaces = SurfaceCountFor(width, height);
        const int needed_surfaces = async_commit_ ? async_surfaces : 1;
        if (async_commit_) {
            async_surface_count_ = async_surfaces;
        }
        bool all_target =
            surface_count_ >= needed_surfaces && surface_count_ <= needed_surfaces;
        for (int index = 0; index < needed_surfaces; ++index) {
            const auto& state = surfaces_[index];
            if (state.surface == nullptr || state.width != target_width ||
                state.height != target_height) {
                all_target = false;
                break;
            }
        }
        if (all_target) {
            content_width_ = DipExtent(width);
            content_height_ = DipExtent(height);
            full_redraw_required_ = true;
            return Result<void>::Ok();
        }

        if (async_commit_) {
            PrepareForResize();
        }
        for (int index = 0; index < needed_surfaces; ++index) {
            auto& state = surfaces_[index];
            if (state.surface == nullptr) {
                HRESULT result = dcomp_device_->CreateVirtualSurface(
                    static_cast<UINT>(target_width),
                    static_cast<UINT>(target_height),
                    DXGI_FORMAT_B8G8R8A8_UNORM,
                    DXGI_ALPHA_MODE_PREMULTIPLIED,
                    state.surface.GetAddressOf());
                if (FAILED(result)) {
                    return Result<void>::Fail(
                        Error{ErrorCode::PlatformFailure, PlatformError("CreateVirtualSurface", result)});
                }

                if (index == 0) {
                    result = visual_->SetContent(state.surface.Get());
                    if (FAILED(result)) {
                        return Result<void>::Fail(
                            Error{ErrorCode::PlatformFailure, PlatformError("SetContent", result)});
                    }
                }
            } else {
                HRESULT result =
                    state.surface->Resize(static_cast<UINT>(target_width), static_cast<UINT>(target_height));
                if (FAILED(result)) {
                    return Result<void>::Fail(
                        Error{ErrorCode::PlatformFailure, PlatformError("Resize", result)});
                }
            }

            state.width = target_width;
            state.height = target_height;
            state.target_bitmap.Reset();
        }
        const int stale_from = std::min(needed_surfaces, kMaxAsyncSurfaces);
        const int stale_end = std::min(surface_count_, kMaxAsyncSurfaces);
        for (int index = stale_from; index < stale_end; ++index) {
            auto& state = surfaces_[index];
            state.surface.Reset();
            state.target_bitmap.Reset();
            state.width = 0;
            state.height = 0;
        }
        surface_count_ = needed_surfaces;
        if (draw_index_ >= surface_count_) {
            draw_index_ = 0;
        }
        target_bound_index_ = -1;
        full_redraw_required_ = true;
        surface_width_ = target_width;
        surface_height_ = target_height;
        content_width_ = DipExtent(width);
        content_height_ = DipExtent(height);
        return Result<void>::Ok();
    }

    void Render(const RECT* dirty_rect = nullptr, bool force_commit = false) noexcept {
        const auto start = std::chrono::steady_clock::now();
        const auto sequence = ++frame_sequence_;
        if (flip_model_) {
            if (swap_chain_ == nullptr) {
                return;
            }
            // Present blocks the caller when the compositor still holds both
            // buffers. Waiting with a zero timeout turns that stall into a
            // skipped frame, which keeps input handling responsive. The skip
            // has to be reported so the window can ask for the frame again:
            // a caller that only renders once (a theme switch) would otherwise
            // keep the old picture on screen.
            if (frame_latency_waitable_ != nullptr &&
                WaitForSingleObjectEx(frame_latency_waitable_, 0, FALSE) != WAIT_OBJECT_0) {
                std::lock_guard<std::mutex> lock(commit_mutex_);
                ++queue_stats_.dropped;
                full_redraw_required_ = true;
                frame_dropped_ = true;
                return;
            }
        } else if (async_commit_) {
            WaitForSurface(draw_index_);
            if (FAILED(EnsureSurfaceSize(draw_index_))) {
                return;
            }
        }
        if (d2d_context_ == nullptr) {
            return;
        }

        auto& surface_state = flip_model_ ? flip_states_[0] : surfaces_[draw_index_];
        if (!flip_model_ && surface_state.surface == nullptr) {
            return;
        }

        RECT update{};
        RECT update_pixels{};
        const RECT* update_ptr = nullptr;
        if (dirty_rect != nullptr) {
            update.left = std::max(0L, dirty_rect->left);
            update.top = std::max(0L, dirty_rect->top);
            update.right = std::min(static_cast<LONG>(content_width_), dirty_rect->right);
            update.bottom = std::min(static_cast<LONG>(content_height_), dirty_rect->bottom);
            if (update.right <= update.left || update.bottom <= update.top) {
                return;
            }
            const float scale = DpiScale();
            update_pixels.left = static_cast<LONG>(std::lround(update.left * scale));
            update_pixels.top = static_cast<LONG>(std::lround(update.top * scale));
            update_pixels.right = static_cast<LONG>(std::lround(update.right * scale));
            update_pixels.bottom = static_cast<LONG>(std::lround(update.bottom * scale));
            update_ptr = &update_pixels;
        }

        if (full_redraw_required_) {
            update_ptr = nullptr;
            full_redraw_required_ = false;
        }

        const D2D1_RECT_F background_rect = update_ptr == nullptr
            ? D2D1::RectF(0.0f, 0.0f, static_cast<float>(content_width_), static_cast<float>(content_height_))
            : D2D1::RectF(
                  static_cast<float>(update.left),
                  static_cast<float>(update.top),
                  static_cast<float>(update.right),
                  static_cast<float>(update.bottom));

        ComPtr<IDXGISurface> dxgi_surface;
        POINT offset{};
        const auto begin_start = std::chrono::steady_clock::now();
        HRESULT result = E_FAIL;
        if (flip_model_) {
            result = swap_chain_->GetBuffer(
                0,
                __uuidof(IDXGISurface),
                reinterpret_cast<void**>(dxgi_surface.GetAddressOf()));
        } else {
            result = surface_state.surface->BeginDraw(
                update_ptr,
                __uuidof(IDXGISurface),
                reinterpret_cast<void**>(dxgi_surface.GetAddressOf()),
                &offset);
        }
        const auto begin_end = std::chrono::steady_clock::now();
        if (FAILED(result)) {
            if (result == D2DERR_RECREATE_TARGET) {
                device_lost_ = true;
            }
            return;
        }

        if (surface_state.target_bitmap == nullptr) {
            D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                dpi_,
                dpi_);
            result = d2d_context_->CreateBitmapFromDxgiSurface(
                dxgi_surface.Get(), properties, surface_state.target_bitmap.GetAddressOf());
            if (FAILED(result)) {
                if (!flip_model_) {
                    surface_state.surface->EndDraw();
                }
                return;
            }
        }

        if (flip_model_) {
            d2d_context_->SetTarget(surface_state.target_bitmap.Get());
            target_bound_index_ = -2;
        } else if (target_bound_index_ != draw_index_) {
            d2d_context_->SetTarget(surface_state.target_bitmap.Get());
            target_bound_index_ = draw_index_;
        }
        const float scale = DpiScale();
        d2d_context_->SetTransform(D2D1::Matrix3x2F::Translation(
            static_cast<float>(offset.x) / scale,
            static_cast<float>(offset.y) / scale));
        d2d_context_->BeginDraw();
        if (software_render_) {
            DrawSoftwareScene(update_ptr, background_rect);
        } else {
            if (update_ptr != nullptr) {
                d2d_context_->PushAxisAlignedClip(background_rect, D2D1_ANTIALIAS_MODE_ALIASED);
            }
            if (scene_painter_ != nullptr) {
                scene_painter_->Paint(
                    static_cast<float>(content_width_),
                    static_cast<float>(content_height_),
                    background_rect.left,
                    background_rect.top,
                    background_rect.right,
                    background_rect.bottom);
            }
            if (content_ != nullptr) {
                content_->Paint(d2d_context_.Get());
            }
            if (diagnostic_rectangles_ > 0) {
                if (diagnostic_virtual_list_) {
                    constexpr std::uint32_t columns = 64;
                    constexpr float row_step = 10.0f;
                    constexpr float first_y = 100.0f;
                    const std::uint32_t total_rows =
                        (diagnostic_rectangles_ + columns - 1) / columns;
                    const int first_row = std::max(
                        0,
                        static_cast<int>(std::floor(
                            (background_rect.top + diagnostic_scroll_ - first_y) / row_step)));
                    const int last_row = std::min(
                        static_cast<int>(total_rows) - 1,
                        static_cast<int>(std::floor(
                            (background_rect.bottom + diagnostic_scroll_ - first_y) / row_step)));
                    for (int row = first_row; row <= last_row; ++row) {
                        for (std::uint32_t column = 0; column < columns; ++column) {
                            const std::uint32_t index =
                                static_cast<std::uint32_t>(row) * columns + column;
                            if (index >= diagnostic_rectangles_) {
                                break;
                            }
                            const float x = 4.0f + static_cast<float>(column) * 10.0f;
                            const float y = first_y + static_cast<float>(row) * row_step -
                                            diagnostic_scroll_;
                            d2d_context_->FillRectangle(
                                D2D1::RectF(x, y, x + 6.0f, y + 6.0f),
                                (index & 1U) != 0 ? accent_brush_.Get() : text_brush_.Get());
                        }
                    }
                } else {
                    for (std::uint32_t index = 0; index < diagnostic_rectangles_; ++index) {
                        const float x = 4.0f + static_cast<float>(index % 64) * 10.0f;
                        const float y = 100.0f + static_cast<float>((index / 64) % 64) * 10.0f;
                        d2d_context_->FillRectangle(
                            D2D1::RectF(x, y, x + 6.0f, y + 6.0f),
                            (index & 1U) != 0 ? accent_brush_.Get() : text_brush_.Get());
                    }
                }
            }
            if (!diagnostic_text_rows_.empty()) {
                constexpr float first_y = 28.0f;
                const std::uint32_t total_rows =
                    static_cast<std::uint32_t>(diagnostic_text_rows_.size());
                const int first_row = std::max(
                    0,
                    static_cast<int>(std::floor(
                        (background_rect.top + diagnostic_scroll_ - first_y) /
                        diagnostic_row_height_)));
                const int last_row = std::min(
                    static_cast<int>(total_rows) - 1,
                    static_cast<int>(std::floor(
                        (background_rect.bottom + diagnostic_scroll_ - first_y) /
                        diagnostic_row_height_)));
                for (int row = first_row; row <= last_row; ++row) {
                    auto layout = DiagnosticLayout(static_cast<std::uint32_t>(row));
                    if (layout == nullptr) {
                        continue;
                    }
                    d2d_context_->DrawTextLayout(
                        D2D1::Point2F(
                            24.0f,
                            first_y + static_cast<float>(row) * diagnostic_row_height_ -
                                diagnostic_scroll_),
                        layout.Get(),
                        text_brush_.Get());
                }
            }
            if (diagnostic_text_runs_ > 0) {
                const auto draw_diagnostic_text = [&](float x, float y) {
                    if (text_bitmap_ != nullptr) {
                        d2d_context_->DrawBitmap(
                            text_bitmap_.Get(),
                            D2D1::RectF(x, y, x + 180.0f, y + 32.0f),
                            1.0f,
                            D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
                    } else if (text_layout_ != nullptr) {
                        d2d_context_->DrawTextLayout(
                            D2D1::Point2F(x, y),
                            text_layout_.Get(),
                            text_brush_.Get());
                    }
                };
                if (diagnostic_virtual_list_) {
                    constexpr std::uint32_t columns = 8;
                    constexpr float row_step = 20.0f;
                    constexpr float first_y = 28.0f;
                    const std::uint32_t total_rows =
                        (diagnostic_text_runs_ + columns - 1) / columns;
                    const int first_row = std::max(
                        0,
                        static_cast<int>(std::floor(
                            (background_rect.top + diagnostic_scroll_ - first_y) / row_step)));
                    const int last_row = std::min(
                        static_cast<int>(total_rows) - 1,
                        static_cast<int>(std::floor(
                            (background_rect.bottom + diagnostic_scroll_ - first_y) / row_step)));
                    for (int row = first_row; row <= last_row; ++row) {
                        for (std::uint32_t column = 0; column < columns; ++column) {
                            const std::uint32_t index =
                                static_cast<std::uint32_t>(row) * columns + column;
                            if (index >= diagnostic_text_runs_) {
                                break;
                            }
                            draw_diagnostic_text(
                                24.0f + static_cast<float>(column) * 120.0f,
                                first_y + static_cast<float>(row) * row_step -
                                    diagnostic_scroll_);
                        }
                    }
                } else {
                    for (std::uint32_t index = 0; index < diagnostic_text_runs_; ++index) {
                        const float x = 24.0f + static_cast<float>(index % 8) * 12.0f;
                        const float y = 28.0f + static_cast<float>((index / 8) % 32) * 8.0f;
                        draw_diagnostic_text(x, y);
                    }
                }
            }
            if (update_ptr != nullptr) {
                d2d_context_->PopAxisAlignedClip();
            }
        }
        result = d2d_context_->EndDraw();
        if (FAILED(result)) {
            if (flip_model_) {
                d2d_context_->SetTarget(nullptr);
                surface_state.target_bitmap.Reset();
            }
            target_bound_index_ = -1;
            if (result == D2DERR_RECREATE_TARGET) {
                device_lost_ = true;
            }
        }
        const auto draw_end = std::chrono::steady_clock::now();

        if (flip_model_) {
            if (FAILED(result)) {
                return;
            }
            d2d_context_->SetTarget(nullptr);
            target_bound_index_ = -1;
            const auto present_start = std::chrono::steady_clock::now();
            const UINT present_interval = first_flip_present_ ? 1u : 0u;
            HRESULT present_result = swap_chain_->Present(present_interval, 0);
            const auto present_end = std::chrono::steady_clock::now();
            if (present_result == DXGI_ERROR_WAS_STILL_DRAWING) {
                std::lock_guard<std::mutex> lock(commit_mutex_);
                ++queue_stats_.dropped;
                return;
            }
            if (FAILED(present_result)) {
                if (present_result == DXGI_ERROR_DEVICE_REMOVED ||
                    present_result == DXGI_ERROR_DEVICE_RESET) {
                    device_lost_ = true;
                }
                return;
            }
            first_flip_present_ = false;
            last_commit_ms_ =
                std::chrono::duration<double, std::milli>(present_end - present_start).count();
            if (dcomp_device_ != nullptr) {
                dcomp_device_->Commit();
            }
            commit_count_.fetch_add(1, std::memory_order_relaxed);
            commit_pending_ = false;
            last_commit_time_ = present_end;

            FrameTimings timings;
            timings.sequence = sequence;
            timings.begin_draw_ms = std::chrono::duration<double, std::milli>(
                begin_end - begin_start).count();
            timings.draw_ms =
                std::chrono::duration<double, std::milli>(draw_end - begin_end).count();
            timings.end_draw_ms = 0.0;
            timings.commit_ms = last_commit_ms_;
            last_timings_ = timings;

            LARGE_INTEGER present_qpc{};
            QueryPerformanceCounter(&present_qpc);
            FrameLatency latency;
            latency.sequence = sequence;
            latency.queue_ms = 0.0;
            latency.commit_ms = last_commit_ms_;
            latency.present_ms = MillisecondsToNextVblank(present_qpc.QuadPart);
            {
                std::lock_guard<std::mutex> lock(commit_mutex_);
                last_latency_ = latency;
            }

            last_frame_ms_ =
                std::chrono::duration<double, std::milli>(present_end - start).count();
            frame_count_.fetch_add(1, std::memory_order_relaxed);
            return;
        }

        surface_state.surface->EndDraw();
        const auto surface_end = std::chrono::steady_clock::now();
        if (FAILED(result)) {
            return;
        }

        commit_pending_ = true;
        pending_surface_index_ = draw_index_;
        pending_sequence_ = sequence;
        pending_submit_time_ = std::chrono::steady_clock::now();
        LARGE_INTEGER submit_qpc{};
        QueryPerformanceCounter(&submit_qpc);
        pending_submit_qpc_ = submit_qpc.QuadPart;
        bool committed = false;
        if (force_commit || !throttle_commits_ || CommitDue()) {
            committed = Present();
        } else {
            ScheduleCommit();
        }
        const auto frame_end = std::chrono::steady_clock::now();

        FrameTimings timings;
        timings.sequence = sequence;
        timings.begin_draw_ms = std::chrono::duration<double, std::milli>(
            begin_end - begin_start).count();
        timings.draw_ms =
            std::chrono::duration<double, std::milli>(draw_end - begin_end).count();
        timings.end_draw_ms =
            std::chrono::duration<double, std::milli>(surface_end - draw_end).count();
        if (committed && !async_commit_) {
            timings.commit_ms = last_commit_ms_;
        }
        last_timings_ = timings;
        last_frame_ms_ =
            std::chrono::duration<double, std::milli>(frame_end - start).count();
        frame_count_.fetch_add(1, std::memory_order_relaxed);
    }

    bool Present() noexcept {
        if (!commit_pending_ || dcomp_device_ == nullptr) {
            return false;
        }

        if (async_commit_) {
            const int surface_index = pending_surface_index_;
            QueueCommit(
                surface_index,
                pending_sequence_,
                pending_submit_time_,
                pending_submit_qpc_);
            pending_surface_index_ = -1;
            commit_pending_ = false;
            last_commit_time_ = std::chrono::steady_clock::now();
            draw_index_ = (surface_index + 1) % surface_count_;
            CancelCommitTimer();
            return true;
        }

        const auto commit_start = std::chrono::steady_clock::now();
        const HRESULT result = dcomp_device_->Commit();
        const auto commit_end = std::chrono::steady_clock::now();
        last_commit_ms_ = std::chrono::duration<double, std::milli>(
            commit_end - commit_start).count();
        if (FAILED(result)) {
            ScheduleCommit();
            return false;
        }

        commit_pending_ = false;
        last_commit_time_ = commit_end;
        ++commit_count_;
        CancelCommitTimer();

        FrameLatency latency;
        latency.sequence = pending_sequence_;
        latency.commit_ms = last_commit_ms_;
        latency.present_ms = MillisecondsToNextVblank(pending_submit_qpc_);
        {
            std::lock_guard<std::mutex> lock(commit_mutex_);
            last_latency_ = latency;
        }
        return true;
    }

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

    void CommitThreadMain() noexcept {
        const HRESULT com_result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        for (;;) {
            std::unique_lock<std::mutex> lock(commit_mutex_);
            commit_cv_.wait(lock, [this] {
                return !commit_running_ || !commit_queue_.empty();
            });
            if (!commit_running_) {
                break;
            }

            const auto job = commit_queue_.front();
            commit_queue_.pop_front();
            commit_in_flight_ = job.surface_index;
            lock.unlock();

            const auto commit_start = std::chrono::steady_clock::now();
            HRESULT result = E_FAIL;
            if (visual_ != nullptr && surfaces_[job.surface_index].surface != nullptr) {
                result = visual_->SetContent(surfaces_[job.surface_index].surface.Get());
                if (SUCCEEDED(result)) {
                    result = dcomp_device_->Commit();
                }
            }
            const auto commit_end = std::chrono::steady_clock::now();

            FrameLatency latency;
            latency.sequence = job.sequence;
            latency.queue_ms = std::chrono::duration<double, std::milli>(
                commit_start - job.submit_time).count();
            latency.commit_ms = std::chrono::duration<double, std::milli>(
                commit_end - commit_start).count();
            latency.present_ms = MillisecondsToNextVblank(job.submit_qpc);

            lock.lock();
            last_latency_ = latency;
            last_commit_ms_ = latency.commit_ms;
            surface_busy_[job.surface_index] = false;
            commit_in_flight_ = -1;
            if (SUCCEEDED(result)) {
                commit_count_.fetch_add(1, std::memory_order_relaxed);
                ++queue_stats_.completed;
            }
            commit_cv_.notify_all();
        }
        if (com_result == S_OK || com_result == S_FALSE) {
            CoUninitialize();
        }
    }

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

    Result<void> Initialize(HWND hwnd, int width, int height) {
        hwnd_ = hwnd;
        UpdateCommitInterval();
        D3D_FEATURE_LEVEL feature_levels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
        };

        HRESULT result = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            feature_levels,
            ARRAYSIZE(feature_levels),
            D3D11_SDK_VERSION,
            d3d_device_.GetAddressOf(),
            nullptr,
            nullptr);
        if (FAILED(result)) {
            result = D3D11CreateDevice(
                nullptr,
                D3D_DRIVER_TYPE_WARP,
                nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                feature_levels,
                ARRAYSIZE(feature_levels),
                D3D11_SDK_VERSION,
                d3d_device_.GetAddressOf(),
                nullptr,
                nullptr);
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("D3D11CreateDevice", result)});
            }
        }

        result = d3d_device_.As(&dxgi_device_);
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("QueryInterface IDXGIDevice", result)});
        }
        LogAdapterOnce(dxgi_device_.Get());

        result = DCompositionCreateDevice(
            dxgi_device_.Get(),
            IID_PPV_ARGS(dcomp_device_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("DCompositionCreateDevice", result)});
        }

        result = dcomp_device_->CreateTargetForHwnd(hwnd, TRUE, target_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTargetForHwnd", result)});
        }

        result = dcomp_device_->CreateVisual(visual_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateVisual", result)});
        }

        result = target_->SetRoot(visual_.Get());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("SetRoot", result)});
        }

        D2D1_FACTORY_OPTIONS factory_options{};
        result = D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory1),
            &factory_options,
            reinterpret_cast<void**>(d2d_factory_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("D2D1CreateFactory", result)});
        }

        result = d2d_factory_->CreateDevice(dxgi_device_.Get(), d2d_device_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateDevice", result)});
        }

        result = d2d_device_->CreateDeviceContext(
            D2D1_DEVICE_CONTEXT_OPTIONS_NONE, d2d_context_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateDeviceContext", result)});
        }
        d2d_context_->SetDpi(dpi_, dpi_);

        result = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwrite_factory_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("DWriteCreateFactory", result)});
        }

        result = dwrite_factory_->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            26.0f,
            L"en-US",
            text_format_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTextFormat", result)});
        }

        result = dwrite_factory_->CreateTextLayout(
            L"NopeUI",
            6,
            text_format_.Get(),
            800.0f,
            60.0f,
            text_layout_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTextLayout", result)});
        }

        result = d2d_context_->CreateSolidColorBrush(
            D2D1::ColorF(0x1B1B1B), text_brush_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateSolidColorBrush", result)});
        }

        ComPtr<ID2D1BitmapRenderTarget> text_target;
        if (SUCCEEDED(d2d_context_->CreateCompatibleRenderTarget(
                D2D1::SizeF(360.0f, 64.0f), text_target.GetAddressOf()))) {
            ComPtr<ID2D1SolidColorBrush> cache_brush;
            if (SUCCEEDED(text_target->CreateSolidColorBrush(
                    D2D1::ColorF(0x1B1B1B), cache_brush.GetAddressOf()))) {
                text_target->BeginDraw();
                text_target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
                text_target->DrawTextLayout(
                    D2D1::Point2F(0.0f, 0.0f),
                    text_layout_.Get(),
                    cache_brush.Get());
                if (SUCCEEDED(text_target->EndDraw())) {
                    text_target->GetBitmap(text_bitmap_.GetAddressOf());
                }
            }
        }

        result = d2d_context_->CreateSolidColorBrush(
            D2D1::ColorF(0x0067C0), accent_brush_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateSolidColorBrush", result)});
        }

        software_render_ = GetSystemMetrics(SM_REMOTESESSION) != 0;

        auto painter_result = graphics::ScenePainter::Create(
            d2d_context_.Get(),
            palette_);
        if (!painter_result.ok()) {
            return Result<void>::Fail(painter_result.error());
        }
        scene_painter_ = std::move(painter_result.value());

        auto surface_result = Resize(width, height);
        if (!surface_result.ok()) {
            return surface_result;
        }

        Render(nullptr, true);
        SetAsyncCommit(true);
        return Result<void>::Ok();
    }

    void ReleaseSurface() noexcept {
        CancelCommitTimer();
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
            state.width = 0;
            state.height = 0;
        }
        if (frame_latency_waitable_ != nullptr) {
            CloseHandle(frame_latency_waitable_);
            frame_latency_waitable_ = nullptr;
        }
        swap_chain_.Reset();
        for (auto& state : surfaces_) {
            state.target_bitmap.Reset();
            state.surface.Reset();
        }
        surface_count_ = 0;
        target_bound_index_ = -1;
        surface_width_ = 0;
        surface_height_ = 0;
        content_width_ = 0;
        content_height_ = 0;
    }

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
