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

#include "nopeui/base/diagnostic.h"
#include "nopeui/base/strings.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/scene.h"
#include "nopeui/layout/style.h"
#include "nopeui/platform/automation.h"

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

namespace {
constexpr const wchar_t* kWindowClassName = L"NopeUI.Window";
constexpr UINT_PTR kLiveResizeTimerId = 2;
constexpr UINT_PTR kResizeSettleTimerId = 3;
constexpr UINT_PTR kToolTipTimerId = 4;
constexpr UINT_PTR kFrameRetryTimerId = 5;
constexpr UINT kToolTipDelayMs = 600;
constexpr UINT kFrameRetryIntervalMs = 4;
constexpr UINT kClosePopupMessage = WM_APP + 7;
constexpr UINT kRecreateGraphicsMessage = WM_APP + 8;
constexpr UINT kLiveResizeIntervalMs = 8;
constexpr UINT kResizeSettleIntervalMs = 300;

void EnableDpiAwareness() noexcept {
    static std::once_flag once;
    std::call_once(once, [] {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    });
}

float DpiScaleFrom(UINT dpi) noexcept {
    return dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
}

UINT QueryWindowDpi(HWND hwnd) noexcept {
    if (hwnd != nullptr) {
        const UINT dpi = GetDpiForWindow(hwnd);
        if (dpi > 0) {
            return dpi;
        }
    }
    const UINT dpi = GetDpiForSystem();
    return dpi > 0 ? dpi : 96;
}

std::wstring ToWideString(std::u16string_view text) {
    std::wstring result;
    result.reserve(text.size());
    for (const char16_t character : text) {
        result.push_back(static_cast<wchar_t>(character));
    }
    return result;
}

std::wstring ReadImeString(HWND hwnd, DWORD type) {
    HIMC context = ImmGetContext(hwnd);
    if (context == nullptr) {
        return {};
    }
    const LONG bytes = ImmGetCompositionStringW(context, type, nullptr, 0);
    std::wstring text;
    if (bytes > 0) {
        text.resize(static_cast<std::size_t>(bytes) / sizeof(wchar_t));
        ImmGetCompositionStringW(
            context,
            type,
            text.data(),
            static_cast<DWORD>(bytes));
    }
    ImmReleaseContext(hwnd, context);
    return text;
}

}  // namespace

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

graphics::ScenePalette PaletteFromTheme(const Theme& theme) noexcept {
    graphics::ScenePalette palette;
    palette.background = theme.background;
    palette.accent = theme.accent;
    palette.text = theme.text;
    return palette;
}

}  // namespace

Window::Window() noexcept : theme_(SystemTheme()) {}

bool Window::EnsureWindowClass() noexcept {
    static std::once_flag once;
    static bool registered = false;

    std::call_once(once, [] {
        WNDCLASSEXW window_class{};
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = &Window::WndProc;
        window_class.hInstance = GetModuleHandleW(nullptr);
        window_class.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        window_class.lpszClassName = kWindowClassName;

        registered = RegisterClassExW(&window_class) != 0;
    });

    return registered;
}

Result<Ref<Window>> Window::Create(int width, int height, std::u16string_view title) {
    if (width <= 0 || height <= 0) {
        return Result<Ref<Window>>::Fail(
            Error{ErrorCode::InvalidArgument, "window size must be positive"});
    }

    EnableDpiAwareness();
    if (!EnsureWindowClass()) {
        return Result<Ref<Window>>::Fail(
            Error{ErrorCode::PlatformFailure, "RegisterClassExW failed with error " +
                                                  std::to_string(GetLastError())});
    }

    Ref<Window> window(new Window());
    const std::wstring native_title = ToWideString(title);
    const float initial_scale = DpiScaleFrom(GetDpiForSystem());
    const int pixel_width = static_cast<int>(std::lround(static_cast<double>(width) * initial_scale));
    const int pixel_height = static_cast<int>(std::lround(static_cast<double>(height) * initial_scale));

    HWND hwnd = CreateWindowExW(
        0,
        kWindowClassName,
        native_title.c_str(),
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        pixel_width,
        pixel_height,
        nullptr,
        nullptr,
        GetModuleHandleW(nullptr),
        window.Get());

    if (hwnd == nullptr) {
        return Result<Ref<Window>>::Fail(
            Error{ErrorCode::PlatformFailure, "CreateWindowExW failed with error " +
                                                  std::to_string(GetLastError())});
    }

    window->hwnd_ = hwnd;

    // CreateWindowExW sizes the native window in physical pixels. The API
    // accepts logical DIPs, so scale the outer window to the DPI of the
    // monitor the new window actually landed on before creating the swap chain
    // or laying out content.
    const UINT dpi = QueryWindowDpi(hwnd);
    const int scaled_width = static_cast<int>(
        std::lround(static_cast<double>(width) * DpiScaleFrom(dpi)));
    const int scaled_height = static_cast<int>(
        std::lround(static_cast<double>(height) * DpiScaleFrom(dpi)));
    const BOOL resized = SetWindowPos(
            hwnd,
            nullptr,
            0,
            0,
            scaled_width,
            scaled_height,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (resized == FALSE) {
        window->Close();
        return Result<Ref<Window>>::Fail(
            Error{ErrorCode::PlatformFailure, "SetWindowPos failed with error " +
                                                  std::to_string(GetLastError())});
    }

    RECT client{};
    if (!GetClientRect(hwnd, &client)) {
        window->Close();
        return Result<Ref<Window>>::Fail(
            Error{ErrorCode::PlatformFailure, "GetClientRect failed with error " +
                                                  std::to_string(GetLastError())});
    }

    auto graphics = WindowGraphics::Create(
        hwnd, client.right - client.left, client.bottom - client.top);
    if (!graphics.ok()) {
        window->Close();
        return Result<Ref<Window>>::Fail(graphics.error());
    }

    window->scale_ = DpiScaleFrom(dpi);
    window->graphics_ = std::move(graphics).value();
    window->graphics_->SetDpi(static_cast<float>(dpi));
    window->graphics_->SetPalette(PaletteFromTheme(window->theme_));
    window->UpdateClientMetrics(client.right - client.left, client.bottom - client.top);
    LogMessage(
        LogLevel::Info,
        "window created: " + std::to_string(width) + "x" + std::to_string(height) +
            " dip, dpi " + std::to_string(dpi) +
            (window->graphics_->IsSoftwareRender() ? ", software render path"
                                                   : ", hardware render path"));
    return Result<Ref<Window>>::Ok(std::move(window));
}

Window::~Window() {
    ReleaseAutomation(this);
    ReleaseGraphics();
    if (root_ != nullptr) {
        root_->Release();
        root_ = nullptr;
    }
    if (style_sheet_ != nullptr) {
        style_sheet_->Release();
        style_sheet_ = nullptr;
    }
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void Window::Show() noexcept {
    if (hwnd_ != nullptr) {
        if (graphics_ != nullptr && !graphics_->IsSoftwareRender()) {
            graphics_->SetFlipModel(true);
            if (!graphics_->IsFlipModel()) {
                graphics_->SetAsyncCommit(true);
            }
        }
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
        if (graphics_ != nullptr) {
            graphics_->UpdateCommitInterval();
            graphics_->RefreshComposition();
            if (resize_pending_) {
                RenderPendingResize();
            } else {
                graphics_->Render(nullptr, true);
            }
        }
    }
}

void Window::Hide() noexcept {
    if (hwnd_ != nullptr) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void Window::Close() noexcept {
    ReleaseGraphics();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
    }
}

bool Window::IsVisible() const noexcept {
    return hwnd_ != nullptr && IsWindowVisible(hwnd_) != FALSE;
}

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
        if (!recreate_pending_ && hwnd_ != nullptr) {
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

void Window::SetContent(Ref<Element> content) noexcept {
    if (root_ != nullptr) {
        root_->ClearPopup();
        root_->SetPrimaryContent(Ref<Element>());
    } else if (content_) {
        content_->SetParent(nullptr);
    }
    content_ = std::move(content);
    hovered_ = nullptr;
    pressed_ = nullptr;
    focused_ = nullptr;
    previous_focus_ = nullptr;
    popup_close_pending_ = false;
    popup_is_tooltip_ = false;
    tracking_mouse_ = false;

    if (content_) {
        if (root_ == nullptr) {
            Ref<OverlayRoot> created = OverlayRoot::Create();
            root_ = created.Get();
            root_->AddRef();
            root_->SetTheme(&theme_);
            root_->SetInvalidateHandler([this] { RenderFrame(); });
            root_->SetRelayoutHandler([this] {
                LayoutContent(client_width_, client_height_);
                RenderFrame();
            });
            root_->SetPopupHandler(
                [this](Ref<Element> popup, Point anchor) {
                    ShowPopup(std::move(popup), anchor);
                },
                [this] { ClosePopup(); });
        }
        root_->SetPrimaryContent(content_);
        content_->RefreshThemeResources();
    } else if (root_ != nullptr) {
        root_->Release();
        root_ = nullptr;
    }

    ApplyStyleSheet();
    if (graphics_ != nullptr) {
        graphics_->SetContent(root_);
    }
    LayoutContent(client_width_, client_height_);
    RenderFrame();
}

Element* Window::Content() const noexcept {
    return content_.Get();
}

void Window::ShowPopup(Ref<Element> popup, Point anchor) noexcept {
    if (!popup || !content_) {
        return;
    }
    if (root_ == nullptr) {
        Ref<OverlayRoot> created = OverlayRoot::Create();
        root_ = created.Get();
        root_->AddRef();
        root_->SetTheme(&theme_);
        root_->SetInvalidateHandler([this] { RenderFrame(); });
        root_->SetRelayoutHandler([this] {
            LayoutContent(client_width_, client_height_);
            RenderFrame();
        });
        root_->SetPopupHandler(
            [this](Ref<Element> popup, Point anchor) {
                ShowPopup(std::move(popup), anchor);
            },
            [this] { ClosePopup(); });
        root_->SetPrimaryContent(content_);
        if (graphics_ != nullptr) {
            graphics_->SetContent(root_);
        }
    }
    if (root_->HasPopup()) {
        root_->NotifyPopupClosed();
        root_->ClearPopup();
    } else {
        previous_focus_ = focused_;
    }
    popup_close_pending_ = false;
    popup_is_tooltip_ = false;
    if (tooltip_timer_active_ && hwnd_ != nullptr) {
        KillTimer(hwnd_, kToolTipTimerId);
        tooltip_timer_active_ = false;
    }
    root_->SetPopup(std::move(popup), anchor);
    if (root_->Popup() != nullptr) {
        root_->Popup()->OnPopupOpened();
    }
    LayoutContent(client_width_, client_height_);
    if (root_->HasPopup() && root_->Popup() != nullptr && root_->Popup()->IsFocusable()) {
        FocusElement(root_->Popup());
    }
    RenderFrame();
}

void Window::ClosePopup() noexcept {
    if (!root_ || !root_->HasPopup() || popup_close_pending_) {
        return;
    }
    popup_close_pending_ = true;
    pending_close_generation_ = root_->Generation();
    if (hwnd_ != nullptr) {
        PostMessageW(hwnd_, kClosePopupMessage, 0, 0);
    }
}

bool Window::HasPopup() const noexcept {
    return root_ && root_->HasPopup();
}

void Window::SetStyleSheet(Ref<StyleSheet> style_sheet) noexcept {
    if (style_sheet_ != nullptr) {
        style_sheet_->Release();
    }
    style_sheet_ = style_sheet.Get();
    if (style_sheet_ != nullptr) {
        style_sheet_->AddRef();
    }
    ApplyStyleSheet();
    LayoutContent(client_width_, client_height_);
    RenderFrame();
}

StyleSheet* Window::GetStyleSheet() const noexcept {
    return style_sheet_;
}

void Window::ApplyStyleSheet() noexcept {
    if (content_ && style_sheet_) {
        style_sheet_->ApplyTo(*content_);
    }
}

void Window::SetTheme(Theme theme) noexcept {
    theme_ = std::move(theme);
    if (root_) {
        root_->SetTheme(&theme_);
        root_->RefreshThemeResources();
        LayoutContent(client_width_, client_height_);
    }
    if (graphics_ != nullptr) {
        graphics_->SetPalette(PaletteFromTheme(theme_));
    }
    RenderFrame();
}

const Theme& Window::GetTheme() const noexcept {
    return theme_;
}

void Window::LayoutContent(int width, int height) noexcept {
    if (width <= 0 || height <= 0) {
        return;
    }
    const Size available{
        static_cast<float>(width),
        static_cast<float>(height)};
    if (root_) {
        root_->Measure(available);
        root_->Arrange(Rect{
            0.0f,
            0.0f,
            static_cast<float>(width),
            static_cast<float>(height)});
        return;
    }
    if (!content_) {
        return;
    }
    content_->Measure(available);
    content_->Arrange(Rect{
        0.0f,
        0.0f,
        static_cast<float>(width),
        static_cast<float>(height)});
}

void Window::OnMouseMove(Point point) noexcept {
    pointer_ = point;
    if (!root_ || graphics_ == nullptr) {
        return;
    }
    if (!tracking_mouse_ && hwnd_ != nullptr) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = hwnd_;
        TrackMouseEvent(&track);
        tracking_mouse_ = true;
    }

    if (root_->HasPopup() && !root_->PopupContains(point)) {
        if (popup_is_tooltip_) {
            ClosePopup();
        }
        if (hovered_ != nullptr) {
            hovered_->OnPointerLeave();
            hovered_ = nullptr;
            UpdateToolTipTimer();
            RenderFrame();
        }
        return;
    }

    Element* hit = root_->HitTest(point);
    if (pressed_ != nullptr) {
        // Pointer capture: while a button or scroll thumb is held, moves go to it.
        pressed_->OnPointerMove(point);
        return;
    }
    bool changed = false;
    if (hit != hovered_) {
        if (hovered_ != nullptr) {
            hovered_->OnPointerLeave();
        }
        hovered_ = hit;
        if (hit != nullptr) {
            hit->OnPointerEnter();
        }
        changed = true;
        UpdateToolTipTimer();
    }
    if (hovered_ != nullptr) {
        hovered_->OnPointerMove(point);
    }
    if (changed) {
        RenderFrame();
    }
}

void Window::OnMouseDown(Point point) noexcept {
    pointer_ = point;
    if (!root_) {
        return;
    }
    if (root_->HasPopup()) {
        if (popup_is_tooltip_) {
            root_->ClearPopup();
            popup_is_tooltip_ = false;
            popup_close_pending_ = false;
        } else if (!root_->PopupContains(point)) {
            ClosePopup();
            return;
        }
    }
    Element* hit = root_->HitTest(point);
    FocusElement(hit != nullptr && hit->IsFocusable() ? hit : nullptr);
    pressed_ = hit;
    if (hit != nullptr) {
        hit->OnPointerDown(point);
    }
    UpdateToolTipTimer();
    RenderFrame();
}

void Window::OnMouseUp(Point point) noexcept {
    Element* pressed = pressed_;
    pressed_ = nullptr;
    if (pressed != nullptr) {
        pressed->OnPointerUp(point);
        if (pressed->ClosePopupOnClick()) {
            ClosePopup();
        }
        RenderFrame();
    }
}

void Window::OnRightMouseDown(Point point) noexcept {
    pointer_ = point;
    if (!root_) {
        return;
    }
    if (root_->HasPopup()) {
        if (popup_is_tooltip_) {
            root_->ClearPopup();
            popup_is_tooltip_ = false;
            popup_close_pending_ = false;
        } else {
            ClosePopup();
            return;
        }
    }
    Element* hit = root_->HitTest(point);
    while (hit != nullptr) {
        if (hit->GetContextMenu() != nullptr) {
            Element* menu = hit->GetContextMenu();
            menu->AddRef();
            ShowPopup(Ref<Element>(menu), point);
            popup_is_tooltip_ = false;
            return;
        }
        hit = hit->Parent();
    }
}

void Window::OnMouseLeave() noexcept {
    tracking_mouse_ = false;
    if (popup_is_tooltip_) {
        ClosePopup();
    }
    if (hovered_ == nullptr) {
        return;
    }
    hovered_->OnPointerLeave();
    hovered_ = nullptr;
    CancelPointerPress();
    UpdateToolTipTimer();
    RenderFrame();
}

void Window::CancelPointerPress() noexcept {
    if (pressed_ == nullptr) {
        return;
    }
    Element* pressed = pressed_;
    pressed_ = nullptr;
    // A point far outside every element cancels the press instead of
    // activating it; controls that only track drag state end it regardless.
    pressed->OnPointerUp(Point{-100000.0f, -100000.0f});
    RenderFrame();
}

void Window::OnMouseWheel(Point point, int delta) noexcept {
    if (!root_ || delta == 0) {
        return;
    }
    if (root_->HasPopup() && !root_->PopupContains(point)) {
        ClosePopup();
        return;
    }
    Element* hit = root_->HitTest(point);
    if (hit != nullptr) {
        // A handler that consumes the wheel is expected to invalidate itself.
        hit->BubbleWheel(delta);
    }
}

void Window::OnToolTipTimer() noexcept {
    tooltip_timer_active_ = false;
    if (hwnd_ != nullptr) {
        KillTimer(hwnd_, kToolTipTimerId);
    }
    if (root_ == nullptr || root_->HasPopup() || hovered_ == nullptr) {
        return;
    }
    const std::wstring text = ToolTipFor(hovered_);
    if (text.empty()) {
        return;
    }
    auto tip = ToolTip::Create(text);
    const Rect bounds = hovered_->Bounds();
    ShowPopup(std::move(tip), Point{bounds.x + 4.0f, bounds.Bottom() + 6.0f});
    popup_is_tooltip_ = true;
}

void Window::UpdateToolTipTimer() noexcept {
    if (hwnd_ == nullptr) {
        return;
    }
    if (tooltip_timer_active_) {
        KillTimer(hwnd_, kToolTipTimerId);
        tooltip_timer_active_ = false;
    }
    if (hovered_ == nullptr || root_ == nullptr || root_->HasPopup()) {
        return;
    }
    if (ToolTipFor(hovered_).empty()) {
        return;
    }
    SetTimer(hwnd_, kToolTipTimerId, kToolTipDelayMs, nullptr);
    tooltip_timer_active_ = true;
}

std::wstring Window::ToolTipFor(const Element* element) const {
    const Element* node = element;
    while (node != nullptr) {
        const std::wstring text = ToolTipService::GetToolTip(node);
        if (!text.empty()) {
            return text;
        }
        node = node->Parent();
    }
    return {};
}

void Window::FocusElement(Element* element) noexcept {
    if (focused_ == element) {
        return;
    }
    if (focused_ != nullptr) {
        focused_->SetFocused(false);
    }
    focused_ = element;
    if (focused_ != nullptr) {
        focused_->SetFocused(true);
        Element* node = focused_->Parent();
        while (node != nullptr) {
            node->BringChildIntoView(focused_);
            node = node->Parent();
        }
    }
    NotifyAutomationFocus(this, focused_);
}

void Window::FocusFromAccessibility(Element* element) noexcept {
    if (hwnd_ != nullptr) {
        ::SetFocus(hwnd_);
    }
    FocusElement(element);
    RenderFrame();
}

void Window::MoveFocus(bool forward) noexcept {
    if (!root_) {
        return;
    }
    std::vector<Element*> focusables;
    root_->GatherFocusables(focusables);
    if (focusables.empty()) {
        return;
    }

    std::size_t index = focusables.size();
    for (std::size_t i = 0; i < focusables.size(); ++i) {
        if (focusables[i] == focused_) {
            index = i;
            break;
        }
    }
    std::size_t next = 0;
    if (forward) {
        next = index < focusables.size() ? (index + 1) % focusables.size() : 0;
    } else {
        next = index == 0 ? focusables.size() - 1
                          : (index < focusables.size() ? index - 1 : focusables.size() - 1);
    }
    FocusElement(focusables[next]);
    RenderFrame();
}

void Window::ClearFocus() noexcept {
    if (focused_ == nullptr) {
        return;
    }
    focused_->SetFocused(false);
    focused_ = nullptr;
    RenderFrame();
}

bool Window::OnKeyDown(unsigned int key) noexcept {
    if (key == VK_ESCAPE && root_ && root_->HasPopup()) {
        ClosePopup();
        return true;
    }
    Element* node = focused_;
    while (node != nullptr) {
        if (node->OnKeyDown(key)) {
            return true;
        }
        node = node->Parent();
    }
    return false;
}

bool Window::OnKeyUp(unsigned int key) noexcept {
    Element* node = focused_;
    while (node != nullptr) {
        if (node->OnKeyUp(key)) {
            return true;
        }
        node = node->Parent();
    }
    return false;
}

bool Window::OnChar(wchar_t character) noexcept {
    if (focused_ == nullptr) {
        return false;
    }
    return focused_->OnChar(character);
}

void Window::OnImeStart() noexcept {
    if (focused_ == nullptr) {
        return;
    }
    focused_->OnImeStart();
    HIMC context = ImmGetContext(hwnd_);
    if (context == nullptr) {
        return;
    }
    COMPOSITIONFORM form{};
    form.dwStyle = CFS_POINT;
    const Point caret = focused_->ImeCaretPoint();
    form.ptCurrentPos.x = static_cast<LONG>(caret.x);
    form.ptCurrentPos.y = static_cast<LONG>(caret.y);
    ImmSetCompositionWindow(context, &form);
    ImmReleaseContext(hwnd_, context);
}

void Window::OnImeComposition(std::wstring_view text) noexcept {
    if (focused_ != nullptr) {
        focused_->OnImeComposition(text);
    }
}

void Window::OnImeResult(std::wstring_view text) noexcept {
    if (focused_ != nullptr) {
        focused_->OnImeResult(text);
    }
}

void Window::OnImeEnd() noexcept {
    if (focused_ != nullptr) {
        focused_->OnImeEnd();
    }
}

HWND Window::Handle() const noexcept {
    return hwnd_;
}

void Window::UpdateClientMetrics(int pixel_width, int pixel_height) noexcept {
    if (pixel_width <= 0 || pixel_height <= 0) {
        return;
    }
    client_pixel_width_ = pixel_width;
    client_pixel_height_ = pixel_height;
    const UINT dpi = dpi_change_active_ && pending_dpi_ != 0 ? pending_dpi_
                                                             : QueryWindowDpi(hwnd_);
    scale_ = DpiScaleFrom(dpi);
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
        return;
    }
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

LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Window* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (message == WM_NCCREATE) {
        const auto* create_struct = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        window = static_cast<Window*>(create_struct->lpCreateParams);
        if (window != nullptr) {
            window->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
        }
    }

    switch (message) {
        case kRecreateGraphicsMessage:
            if (window != nullptr) {
                window->RecreateGraphics();
            }
            return 0;

        case kClosePopupMessage:
            if (window != nullptr && window->root_) {
                const bool close =
                    window->popup_close_pending_ && window->root_->HasPopup() &&
                    window->pending_close_generation_ == window->root_->Generation();
                window->popup_close_pending_ = false;
                if (!close) {
                    return 0;
                }
                const bool was_tooltip = window->popup_is_tooltip_;
                window->popup_is_tooltip_ = false;
                Element* focused = window->focused_;
                bool focus_in_content = false;
                Element* node = focused;
                while (node != nullptr) {
                    if (node == window->content_.Get()) {
                        focus_in_content = true;
                        break;
                    }
                    node = node->Parent();
                }
                if (!focus_in_content) {
                    window->ClearFocus();
                }
                window->root_->ClearPopup();
                window->root_->NotifyPopupClosed();
                if (!was_tooltip && window->previous_focus_ != nullptr &&
                    window->previous_focus_ != focused) {
                    window->FocusElement(window->previous_focus_);
                }
                window->previous_focus_ = nullptr;
                window->LayoutContent(window->client_width_, window->client_height_);
                window->RenderFrame();
            }
            return 0;

        case WM_CAPTURECHANGED:
            if (window != nullptr) {
                window->EndLiveResize();
                window->CancelPointerPress();
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            if (window != nullptr) {
                window->ReleaseGraphics();
                window->hwnd_ = nullptr;
            }
            PostQuitMessage(0);
            return 0;

        case WM_SIZING:
            if (window != nullptr && lparam != 0) {
                window->OnSizing(*reinterpret_cast<const RECT*>(lparam));
            }
            return TRUE;

        case WM_NCLBUTTONDOWN:
            if (window != nullptr && wparam >= HTLEFT && wparam <= HTBOTTOMRIGHT) {
                window->BeginLiveResize();
            }
            break;

        case WM_ENTERSIZEMOVE:
            if (window != nullptr) {
                window->BeginLiveResize();
            }
            return 0;

        case WM_EXITSIZEMOVE:
            if (window != nullptr) {
                window->EndLiveResize();
            }
            return 0;

        case WM_WINDOWPOSCHANGED:
            DefWindowProcW(hwnd, message, wparam, lparam);
            if (window != nullptr) {
                window->RenderLiveResize();
            }
            return 0;

        case WM_SIZE:
            if (window != nullptr && wparam != SIZE_MINIMIZED) {
                window->OnSize(LOWORD(lparam), HIWORD(lparam));
            }
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_MOUSEMOVE:
            if (window != nullptr) {
                window->OnMouseMove(window->ToClientDip(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
            }
            return 0;

        case WM_MOUSELEAVE:
            if (window != nullptr) {
                window->OnMouseLeave();
            }
            return 0;

        case WM_MOUSEWHEEL: {
            if (window != nullptr) {
                POINT cursor{
                    GET_X_LPARAM(lparam),
                    GET_Y_LPARAM(lparam)};
                ScreenToClient(hwnd, &cursor);
                window->OnMouseWheel(
                    window->ToClientDip(cursor.x, cursor.y),
                    GET_WHEEL_DELTA_WPARAM(wparam));
            }
            return 0;
        }

        case WM_RBUTTONDOWN:
            if (window != nullptr) {
                window->OnRightMouseDown(window->ToClientDip(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
            }
            return 0;

        case WM_RBUTTONUP:
            return 0;

        case WM_LBUTTONDOWN:
            if (window != nullptr) {
                window->OnMouseDown(window->ToClientDip(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
                SetCapture(hwnd);
            }
            return 0;

        case WM_LBUTTONUP:
            if (window != nullptr) {
                window->OnMouseUp(window->ToClientDip(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
                ReleaseCapture();
            }
            return 0;

        case WM_KEYDOWN: {
            if (window != nullptr) {
                const unsigned int key = static_cast<unsigned int>(wparam);
                if (key == VK_TAB) {
                    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    window->MoveFocus(!shift);
                    return 0;
                }
                if (window->OnKeyDown(key)) {
                    return 0;
                }
            }
            break;
        }

        case WM_CHAR:
            if (window != nullptr &&
                window->OnChar(static_cast<wchar_t>(wparam))) {
                return 0;
            }
            break;

        case WM_GETOBJECT: {
            LRESULT result = 0;
            if (window != nullptr &&
                HandleAutomationGetObject(window, hwnd, wparam, lparam, &result)) {
                return result;
            }
            break;
        }

        case WM_IME_STARTCOMPOSITION:
            if (window != nullptr) {
                window->OnImeStart();
                return 0;
            }
            break;

        case WM_IME_COMPOSITION:
            if (window != nullptr) {
                if ((lparam & GCS_RESULTSTR) != 0) {
                    window->OnImeResult(ReadImeString(hwnd, GCS_RESULTSTR));
                }
                if ((lparam & GCS_COMPSTR) != 0) {
                    window->OnImeComposition(ReadImeString(hwnd, GCS_COMPSTR));
                }
                return 0;
            }
            break;

        case WM_IME_ENDCOMPOSITION:
            if (window != nullptr) {
                window->OnImeEnd();
                return 0;
            }
            break;

        case WM_KEYUP:
            if (window != nullptr &&
                window->OnKeyUp(static_cast<unsigned int>(wparam))) {
                return 0;
            }
            break;

        case WM_KILLFOCUS:
            if (window != nullptr) {
                // Keep the logical focus so typing resumes when the window is
                // activated again; only transient layers go away.
                window->ClosePopup();
                window->CancelPointerPress();
            }
            break;

        case WM_SETFOCUS:
            if (window != nullptr) {
                window->RenderFrame();
            }
            break;

        case WM_TIMER:
            if (window != nullptr && wparam == kCommitTimerId) {
                window->Present();
                return 0;
            }
            if (window != nullptr && wparam == kLiveResizeTimerId) {
                window->RenderLiveResize();
                return 0;
            }
            if (window != nullptr && wparam == kResizeSettleTimerId) {
                window->CompactResize();
                return 0;
            }
            if (window != nullptr && wparam == kToolTipTimerId) {
                window->OnToolTipTimer();
                return 0;
            }
            if (window != nullptr && wparam == kFrameRetryTimerId) {
                KillTimer(hwnd, kFrameRetryTimerId);
                window->RenderFrame();
                return 0;
            }
            break;

        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC device_context = BeginPaint(hwnd, &paint);
            if (window == nullptr || window->graphics_ == nullptr) {
                FillRect(
                    device_context,
                    &paint.rcPaint,
                    static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            }
            EndPaint(hwnd, &paint);
            if (window != nullptr) {
                window->RenderPendingResize();
            }
            return 0;
        }

        case WM_DPICHANGED: {
            const auto* suggested = reinterpret_cast<const RECT*>(lparam);
            SetWindowPos(
                hwnd,
                nullptr,
                suggested->left,
                suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            // Apply the DPI after the resize, because the WM_SIZE handler
            // re-queries the monitor and would otherwise bring back the old
            // scale on the same display.
            if (window != nullptr) {
                window->ApplyDpi(LOWORD(wparam));
            }
            return 0;
        }

        default:
            break;
    }

    return DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace nopeui
