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
#include "nopeui/controls/border.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/scene.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/layout_types.h"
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
#include "text_input_imm32.h"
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
    window->title_ = native_title;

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
    window->text_input_ = std::make_unique<Imm32TextInput>(hwnd, window->scale_);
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
    text_input_.reset();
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
    }
    if (frame_.Get() != nullptr) {
        if (content_) {
            content_->SetParent(nullptr);
        }
        frame_ = Ref<Element>();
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

    RebuildFrame();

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
            root_->SetFocusRequestHandler([this](Element* element) {
                FocusElement(element);
                RenderFrame();
            });
        }
        if (frame_.Get() != nullptr) {
            root_->SetPrimaryContent(frame_);
        } else {
            root_->SetPrimaryContent(content_);
        }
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

void Window::SetCustomTitleBar(bool enabled) noexcept {
    if (custom_title_bar_ == enabled) {
        return;
    }
    custom_title_bar_ = enabled;
    if (hwnd_ != nullptr) {
        const int preference = DWMWCP_ROUND;
        DwmSetWindowAttribute(
            hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    if (root_ != nullptr) {
        root_->SetPrimaryContent(Ref<Element>());
    }
    if (frame_.Get() != nullptr) {
        if (content_) {
            content_->SetParent(nullptr);
        }
        frame_ = Ref<Element>();
    }
    RebuildFrame();
    if (root_ != nullptr && content_) {
        if (frame_.Get() != nullptr) {
            root_->SetPrimaryContent(frame_);
        } else {
            root_->SetPrimaryContent(content_);
        }
    }
    LayoutContent(client_width_, client_height_);
    RenderFrame();
}

void Window::RebuildFrame() noexcept {
    if (!custom_title_bar_ || content_.Get() == nullptr) {
        return;
    }
    auto frame = Grid::Create();
    frame->SetRows({PixelLength(kTitleBarHeightDip), StarLength()});

    auto bar = Border::Create();
    auto row = Grid::Create();
    row->SetColumns({StarLength(), PixelLength(kCaptionButtonWidthDip),
                     PixelLength(kCaptionButtonWidthDip), PixelLength(kCaptionButtonWidthDip)});

    auto title = Label::Create(title_);
    title->SetMargin(Thickness{12.0f, 0.0f, 12.0f, 0.0f});
    title->SetVerticalAlignment(VerticalAlignment::Center);
    row->Add(title);

    const auto add_glyph = [&row](const wchar_t* text, int column) {
        auto glyph = Label::Create(text);
        glyph->SetWidth(kCaptionButtonWidthDip);
        glyph->SetHorizontalAlignment(HorizontalAlignment::Center);
        glyph->SetVerticalAlignment(VerticalAlignment::Center);
        glyph->SetAttachedProperty(GridColumnProperty(), PropertyValue(column));
        row->Add(glyph);
    };
    add_glyph(L"\u2013", 1);
    add_glyph(L"\u25A1", 2);
    add_glyph(L"\u2715", 3);

    bar->SetChild(row);
    frame->Add(bar);

    content_->SetAttachedProperty(GridRowProperty(), PropertyValue(1));
    frame->Add(content_);

    frame_ = frame;
}

LRESULT Window::CustomFrameHitTest(int screen_x, int screen_y) const noexcept {
    if (hwnd_ == nullptr) {
        return HTCLIENT;
    }
    RECT window_rect{};
    GetWindowRect(hwnd_, &window_rect);
    const int dpi = QueryWindowDpi(hwnd_);
    const int frame_x =
        GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    const int frame_y =
        GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    if (IsZoomed(hwnd_) == FALSE) {
        const bool left = screen_x < window_rect.left + frame_x;
        const bool right = screen_x >= window_rect.right - frame_x;
        const bool top = screen_y < window_rect.top + frame_y;
        const bool bottom = screen_y >= window_rect.bottom - frame_y;
        if (top && left) {
            return HTTOPLEFT;
        }
        if (top && right) {
            return HTTOPRIGHT;
        }
        if (bottom && left) {
            return HTBOTTOMLEFT;
        }
        if (bottom && right) {
            return HTBOTTOMRIGHT;
        }
        if (top) {
            return HTTOP;
        }
        if (bottom) {
            return HTBOTTOM;
        }
        if (left) {
            return HTLEFT;
        }
        if (right) {
            return HTRIGHT;
        }
    }

    POINT point{screen_x, screen_y};
    if (ScreenToClient(hwnd_, &point) == FALSE) {
        return HTCLIENT;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const float scale = DpiScaleFrom(QueryWindowDpi(hwnd_));
    const float dip_x = static_cast<float>(point.x) / scale;
    const float dip_y = static_cast<float>(point.y) / scale;
    if (dip_y >= 0.0f && dip_y < kTitleBarHeightDip) {
        const float right_dip = static_cast<float>(client.right) / scale;
        const float buttons_left = right_dip - kCaptionButtonWidthDip * kCaptionButtonCount;
        if (dip_x >= buttons_left) {
            const int index = static_cast<int>((dip_x - buttons_left) / kCaptionButtonWidthDip);
            if (index == 0) {
                return HTMINBUTTON;
            }
            if (index == 1) {
                return HTMAXBUTTON;
            }
            return HTCLOSE;
        }
        return HTCAPTION;
    }
    return HTCLIENT;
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
