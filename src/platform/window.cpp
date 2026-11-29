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
#include "nopeui/a11y/automation.h"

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

HWND Window::Handle() const noexcept {
    return hwnd_;
}

}  // namespace nopeui
