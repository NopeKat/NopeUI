#include "window_graphics.h"

#include <cstdio>
#include <string>

#include "nopeui/base/diagnostic_log.h"

namespace nopeui {

// Drawing one frame and handing it to the compositor.

namespace {

// A dropped frame used to leave no trace, which turned a glyph bug into a
// window that quietly stopped updating. Report each distinct code once, plus
// the count it repeated, and say when frames flow again.
struct FrameFailureState {
    HRESULT code = S_OK;
    unsigned long repeats = 0;
};

FrameFailureState& FailureState() noexcept {
    static FrameFailureState state;
    return state;
}

std::string HexCode(HRESULT result) noexcept {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "0x%08lX", static_cast<unsigned long>(result));
    return buffer;
}

void ReportFrameFailure(const char* stage, HRESULT result) noexcept {
    auto& state = FailureState();
    if (result == state.code) {
        ++state.repeats;
        return;
    }
    std::string text = "frame dropped at ";
    text += stage;
    text += ": ";
    text += HexCode(result);
    if (state.code != S_OK && state.repeats > 0) {
        text += " (previous code repeated " + std::to_string(state.repeats) + " times)";
    }
    LogMessage(LogLevel::Warning, text);
    state.code = result;
    state.repeats = 0;
}

void ReportFrameSuccess() noexcept {
    auto& state = FailureState();
    if (state.code == S_OK) {
        return;
    }
    LogMessage(LogLevel::Info, "frame presentation recovered");
    state.code = S_OK;
    state.repeats = 0;
}

}  // namespace

// DrawSoftwareScene
void WindowGraphics::DrawSoftwareScene(const RECT* update_ptr, const D2D1_RECT_F& background_rect) noexcept {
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

// Render
void WindowGraphics::Render(const RECT* dirty_rect, bool force_commit) noexcept {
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
            ReportFrameFailure(flip_model_ ? "GetBuffer" : "BeginDraw", result);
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
                ReportFrameFailure("CreateBitmapFromDxgiSurface", result);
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
            ReportFrameFailure("EndDraw", result);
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
                ReportFrameFailure("Present", present_result);
                if (present_result == DXGI_ERROR_DEVICE_REMOVED ||
                    present_result == DXGI_ERROR_DEVICE_RESET) {
                    device_lost_ = true;
                }
                return;
            }
            first_flip_present_ = false;
            ReportFrameSuccess();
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

// Present
bool WindowGraphics::Present() noexcept {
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

}  // namespace nopeui
