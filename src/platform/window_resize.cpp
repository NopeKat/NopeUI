#include "nopeui/platform/window.h"

#include <d2d1_1.h>
#include <dcomp.h>
#include <d3d11.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <windowsx.h>
#include <wrl/client.h>

#include "nopeui/base/diagnostic_log.h"
#include "nopeui/base/strings.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/scene.h"
#include "nopeui/layout/style.h"
#include "nopeui/base/text_input.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "host/overlay_root.h"
#include "present/detail.h"
#include "present/window_graphics.h"
#include "window_internal.h"

namespace nopeui {

void Window::UpdateClientMetrics(int pixel_width, int pixel_height) noexcept {
    if (pixel_width <= 0 || pixel_height <= 0) {
        return;
    }
    client_pixel_width_ = pixel_width;
    client_pixel_height_ = pixel_height;
    const UINT dpi = dpi_change_active_ && pending_dpi_ != 0 ? pending_dpi_
                                                             : QueryWindowDpi(hwnd_);
    scale_ = DpiScaleFrom(dpi);
    if (text_input_ != nullptr) {
        text_input_->SetDpiScale(scale_);
    }
    if (graphics_ != nullptr) {
        graphics_->SetDpi(static_cast<float>(dpi));
    }
    client_width_ = std::max(1, static_cast<int>(
        std::lround(static_cast<double>(pixel_width) / static_cast<double>(scale_))));
    client_height_ = std::max(1, static_cast<int>(
        std::lround(static_cast<double>(pixel_height) / static_cast<double>(scale_))));
}

// WM_DPICHANGED carries the new DPI in wParam, which is the value to trust:
// the monitor query only reports the old scale until the move has completed.
// The pending value also covers the resize that the suggested rect triggers,
// so the rebuild does not fall back to the old scale halfway through.

void Window::ApplyDpi(UINT dpi) noexcept {
    if (dpi == 0) {
        return;
    }
    pending_dpi_ = dpi;
    dpi_change_active_ = true;
    scale_ = DpiScaleFrom(dpi);
    if (text_input_ != nullptr) {
        text_input_->SetDpiScale(scale_);
    }
    if (graphics_ != nullptr) {
        graphics_->SetDpi(static_cast<float>(dpi));
    }
    if (client_pixel_width_ > 0 && client_pixel_height_ > 0) {
        client_width_ = std::max(1, static_cast<int>(std::lround(
            static_cast<double>(client_pixel_width_) / static_cast<double>(scale_))));
        client_height_ = std::max(1, static_cast<int>(std::lround(
            static_cast<double>(client_pixel_height_) / static_cast<double>(scale_))));
    }
    if (root_ != nullptr) {
        LayoutContent(client_width_, client_height_);
    }
    RenderFrame();
    dpi_change_active_ = false;
}

Point Window::ToClientDip(int pixel_x, int pixel_y) const noexcept {
    return Point{
        static_cast<float>(pixel_x) / scale_,
        static_cast<float>(pixel_y) / scale_};
}

void Window::OnSize(int width, int height) noexcept {
    if (graphics_ == nullptr || width <= 0 || height <= 0) {
        return;
    }

    if (width == client_pixel_width_ && height == client_pixel_height_ &&
        !resize_pending_) {
        return;
    }

    pending_width_ = width;
    pending_height_ = height;
    resize_pending_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (live_resizing_ || GetCapture() == hwnd_) {
        RenderPendingResize();
    }
}

void Window::OnSizing(const RECT& proposed) noexcept {
    if (graphics_ == nullptr || hwnd_ == nullptr) {
        return;
    }

    RECT window_rect{};
    RECT client_rect{};
    if (GetWindowRect(hwnd_, &window_rect) == FALSE ||
        GetClientRect(hwnd_, &client_rect) == FALSE) {
        return;
    }
    const int border_width = (window_rect.right - window_rect.left) -
                             (client_rect.right - client_rect.left);
    const int border_height = (window_rect.bottom - window_rect.top) -
                              (client_rect.bottom - client_rect.top);
    const int width = proposed.right - proposed.left - border_width;
    const int height = proposed.bottom - proposed.top - border_height;
    if (width <= 0 || height <= 0) {
        return;
    }
    if (width == client_pixel_width_ && height == client_pixel_height_ &&
        !resize_pending_) {
        return;
    }

    pending_width_ = width;
    pending_height_ = height;
    resize_pending_ = true;
    RenderPendingResize();
}

void Window::BeginLiveResize() noexcept {
    live_resizing_ = true;
    if (hwnd_ != nullptr) {
        SetTimer(hwnd_, kLiveResizeTimerId, kLiveResizeIntervalMs, nullptr);
    }
}

void Window::EndLiveResize() noexcept {
    if (hwnd_ != nullptr) {
        KillTimer(hwnd_, kLiveResizeTimerId);
    }
    live_resizing_ = false;
    if (resize_pending_) {
        resize_pending_ = false;
        UpdateClientMetrics(pending_width_, pending_height_);
        ApplyResize(pending_width_, pending_height_);
        return;
    }
    if (resize_deferred_) {
        CompactResize();
        return;
    }
    RenderLiveResize();
}

void Window::RenderLiveResize() noexcept {
    if ((!live_resizing_ && GetCapture() != hwnd_) || graphics_ == nullptr || hwnd_ == nullptr) {
        return;
    }

    RECT client{};
    if (GetClientRect(hwnd_, &client) == FALSE) {
        return;
    }
    const int width = static_cast<int>(client.right - client.left);
    const int height = static_cast<int>(client.bottom - client.top);
    if (width <= 0 || height <= 0) {
        return;
    }
    if (width == client_pixel_width_ && height == client_pixel_height_ &&
        !resize_pending_) {
        return;
    }

    pending_width_ = width;
    pending_height_ = height;
    resize_pending_ = true;
    RenderPendingResize();
}

void Window::RenderPendingResize() noexcept {
    if (!resize_pending_ || graphics_ == nullptr || hwnd_ == nullptr) {
        return;
    }

    resize_pending_ = false;
    const int width = pending_width_;
    const int height = pending_height_;
    UpdateClientMetrics(width, height);

    // A drag fires WM_SIZE every few milliseconds and each buffer rebuild
    // costs more than a frame, which is what stalls the UI thread. The
    // compositor stretches the last frame instead and the buffers are rebuilt
    // once the drag settles.
    if (graphics_->IsFlipModel() && (live_resizing_ || GetCapture() == hwnd_)) {
        resize_deferred_ = true;
        ScheduleResizeSettle();
        return;
    }

    ApplyResize(width, height);
}

void Window::ApplyResize(int width, int height) noexcept {
    const auto resize_start = std::chrono::steady_clock::now();
    auto resized = graphics_->Resize(width, height);
    last_resize_ms_ = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - resize_start).count();
    if (!resized.ok()) {
        // The old buffers stay in place, so the window keeps its previous size
        // until this succeeds. Say why, once per distinct reason.
        static std::string last_resize_error;
        if (resized.error().message != last_resize_error) {
            last_resize_error = resized.error().message;
            LogMessage(LogLevel::Warning, "resize failed: " + last_resize_error);
        }
        resize_pending_ = true;
        return;
    }

    resize_deferred_ = false;
    LayoutContent(client_width_, client_height_);
    RenderGraphics(nullptr, !graphics_->IsAsyncCommitEnabled());
    ScheduleResizeSettle();
}

void Window::ScheduleResizeSettle() noexcept {
    if (hwnd_ != nullptr) {
        SetTimer(hwnd_, kResizeSettleTimerId, kResizeSettleIntervalMs, nullptr);
    }
}

void Window::CompactResize() noexcept {
    if (hwnd_ != nullptr) {
        KillTimer(hwnd_, kResizeSettleTimerId);
    }
    if (live_resizing_ || graphics_ == nullptr || client_pixel_width_ <= 0 ||
        client_pixel_height_ <= 0) {
        ScheduleResizeSettle();
        return;
    }

    const auto resize_start = std::chrono::steady_clock::now();
    auto resized = graphics_->Resize(client_pixel_width_, client_pixel_height_, true);
    last_resize_ms_ = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - resize_start).count();
    if (resized.ok()) {
        if (resize_deferred_) {
            // The drag skipped layout together with the buffer rebuild, so the
            // tree has to be laid out against the settled size before painting.
            LayoutContent(client_width_, client_height_);
            resize_deferred_ = false;
        }
        RenderGraphics(nullptr, true);
    }
}

}  // namespace nopeui
