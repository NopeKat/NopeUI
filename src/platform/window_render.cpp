#include "nopeui/platform/window.h"

#include <d2d1_1.h>
#include <dcomp.h>
#include <d3d11.h>
#include <dwrite.h>
#include <imm.h>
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

double Window::LastFrameMilliseconds() const noexcept {
    return graphics_ != nullptr ? graphics_->LastFrameMilliseconds() : 0.0;
}

FrameTimings Window::LastFrameTimings() const noexcept {
    return graphics_ != nullptr ? graphics_->LastFrameTimings() : FrameTimings{};
}

double Window::LastResizeMilliseconds() const noexcept {
    return last_resize_ms_;
}

FrameLatency Window::LastPresentedFrame() const noexcept {
    return graphics_ != nullptr ? graphics_->LastPresentedFrame() : FrameLatency{};
}

CommitQueueStats Window::AsyncCommitStats() const noexcept {
    return graphics_ != nullptr ? graphics_->AsyncCommitStats() : CommitQueueStats{};
}

bool Window::IsAsyncCommitEnabled() const noexcept {
    return graphics_ != nullptr && graphics_->IsAsyncCommitEnabled();
}

std::uint64_t Window::FrameCount() const noexcept {
    return graphics_ != nullptr ? graphics_->FrameCount() : 0;
}

std::uint64_t Window::CommitCount() const noexcept {
    return graphics_ != nullptr ? graphics_->CommitCount() : 0;
}

void Window::RenderFrame() noexcept {
    if (graphics_ == nullptr) {
        return;
    }
    if (graphics_->TakeDeviceLost()) {
        // A device that keeps failing leaves the window frozen, so give up
        // after a few attempts instead of posting the recreate forever.
        if (!recreate_pending_ && hwnd_ != nullptr &&
            recreate_failures_ < kMaxRecreateFailures) {
            recreate_pending_ = true;
            PostMessageW(hwnd_, kRecreateGraphicsMessage, 0, 0);
        }
        return;
    }

    if (resize_pending_) {
        RenderPendingResize();
        return;
    }

    RenderGraphics(nullptr, false);
}

void Window::SetDiagnosticLoad(
    std::uint32_t rectangles,
    std::uint32_t text_runs,
    bool virtual_list) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetDiagnosticLoad(rectangles, text_runs, virtual_list);
    }
}

void Window::SetDiagnosticScroll(float offset) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetDiagnosticScroll(offset);
    }
}

void Window::SetDiagnosticTextList(
    std::span<const std::wstring> rows,
    float row_height,
    bool cache_layouts) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetDiagnosticTextList(rows, row_height, cache_layouts);
    }
}

void Window::SetDiagnosticAsyncSurfaces(int count) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetDiagnosticAsyncSurfaces(count);
    }
}

int Window::DiagnosticAsyncSurfaceCount() const noexcept {
    return graphics_ != nullptr ? graphics_->DiagnosticAsyncSurfaceCount() : 0;
}

void Window::SetDiagnosticFlipModel(bool enabled) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetFlipModel(enabled);
    }
}

bool Window::IsDiagnosticFlipModel() const noexcept {
    return graphics_ != nullptr && graphics_->IsFlipModel();
}

void Window::RenderFrame(const Rect& dirty_rect) noexcept {
    if (graphics_ == nullptr || dirty_rect.IsEmpty()) {
        return;
    }

    if (resize_pending_) {
        RenderPendingResize();
        return;
    }

    RECT native_rect{};
    native_rect.left = static_cast<LONG>(dirty_rect.x);
    native_rect.top = static_cast<LONG>(dirty_rect.y);
    native_rect.right = static_cast<LONG>(dirty_rect.Right());
    native_rect.bottom = static_cast<LONG>(dirty_rect.Bottom());
    RenderGraphics(&native_rect, false);
}

// A frame can be skipped when the compositor still holds its buffers. Every
// caller that draws has to be told, because a caller that only renders once
// leaves the old picture on screen otherwise.

void Window::RenderGraphics(const RECT* dirty_rect, bool force_commit) noexcept {
    if (graphics_ == nullptr) {
        return;
    }
    graphics_->Render(dirty_rect, force_commit);
    if (graphics_->TakeFrameDropped() && hwnd_ != nullptr) {
        SetTimer(hwnd_, kFrameRetryTimerId, kFrameRetryIntervalMs, nullptr);
    }
}

void Window::Present() noexcept {
    if (graphics_ != nullptr) {
        graphics_->Present();
    }
}

void Window::SetCommitThrottle(bool enabled) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetCommitThrottle(enabled);
    }
}

void Window::SetAsyncCommit(bool enabled) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetAsyncCommit(enabled);
    }
}

void Window::SetSoftwareRender(bool enabled) noexcept {
    if (graphics_ != nullptr) {
        graphics_->SetSoftwareRender(enabled);
    }
}

bool Window::IsSoftwareRender() const noexcept {
    return graphics_ != nullptr && graphics_->IsSoftwareRender();
}

void Window::LayoutContent(int width, int height) noexcept {
    if (width <= 0 || height <= 0) {
        return;
    }
    if (in_layout_) {
        layout_dirty_ = true;
        return;
    }
    const Size available{
        static_cast<float>(width),
        static_cast<float>(height)};
    const Rect bounds{
        0.0f,
        0.0f,
        static_cast<float>(width),
        static_cast<float>(height)};
    in_layout_ = true;
    int passes = 0;
    do {
        layout_dirty_ = false;
        if (root_) {
            root_->Measure(available);
            root_->Arrange(bounds);
        } else if (content_) {
            content_->Measure(available);
            content_->Arrange(bounds);
        } else {
            break;
        }
    } while (layout_dirty_ && ++passes < 4);
    in_layout_ = false;
}

void Window::RecreateGraphics() noexcept {
    recreate_pending_ = false;
    if (hwnd_ == nullptr || root_ == nullptr) {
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
    auto graphics = WindowGraphics::Create(hwnd_, width, height);
    if (!graphics.ok()) {
        // Silent failure here reads as a frozen window, so say why once and
        // count it; RenderFrame stops asking after kMaxRecreateFailures.
        ++recreate_failures_;
        if (!recreate_failure_logged_) {
            recreate_failure_logged_ = true;
            LogMessage(
                LogLevel::Error,
                "graphics recreate failed: " + graphics.error().message);
        }
        return;
    }
    recreate_failures_ = 0;
    recreate_failure_logged_ = false;
    const UINT dpi = QueryWindowDpi(hwnd_);
    scale_ = DpiScaleFrom(dpi);
    graphics_ = std::move(graphics).value();
    graphics_->SetDpi(static_cast<float>(dpi));
    graphics_->SetPalette(PaletteFromTheme(theme_));
    graphics_->SetContent(root_);
    UpdateClientMetrics(width, height);
    root_->SetInvalidateHandler([this] { RenderFrame(); });
    root_->SetRelayoutHandler([this] {
        if (root_ != nullptr) {
            LayoutContent(client_width_, client_height_);
            RenderFrame();
        }
    });
    LayoutContent(client_width_, client_height_);
    RenderFrame();
}

void Window::ReleaseGraphics() noexcept {
    if (hwnd_ != nullptr) {
        KillTimer(hwnd_, kCommitTimerId);
        KillTimer(hwnd_, kLiveResizeTimerId);
        KillTimer(hwnd_, kResizeSettleTimerId);
        KillTimer(hwnd_, kToolTipTimerId);
        KillTimer(hwnd_, kFrameRetryTimerId);
    }
    tooltip_timer_active_ = false;
    if (root_) {
        root_->SetInvalidateHandler(nullptr);
        root_->SetRelayoutHandler(nullptr);
        root_->SetPopupHandler(nullptr, nullptr);
    }
    live_resizing_ = false;
    graphics_.reset();
}

}  // namespace nopeui
