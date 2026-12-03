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
#include "nopeui/controls/border.h"
#include "nopeui/controls/grid.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/graphics/offscreen.h"
#include "nopeui/graphics/scene.h"
#include "nopeui/layout/attached.h"
#include "nopeui/layout/element.h"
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

namespace {

// Caption buttons sit on the title strip, so their hover and pressed fills are
// blended into the strip color instead of relying on transparency.
std::uint32_t BlendCaptionColor(
    std::uint32_t base, std::uint32_t overlay, float amount) noexcept {
    const auto mix = [amount](std::uint32_t from, std::uint32_t to) {
        return static_cast<std::uint32_t>(
            std::lround(static_cast<float>(from) * (1.0f - amount) +
                        static_cast<float>(to) * amount));
    };
    const std::uint32_t red = mix((base >> 16) & 0xFFu, (overlay >> 16) & 0xFFu);
    const std::uint32_t green = mix((base >> 8) & 0xFFu, (overlay >> 8) & 0xFFu);
    const std::uint32_t blue = mix(base & 0xFFu, overlay & 0xFFu);
    return (red << 16) | (green << 8) | blue;
}

// The caption mark repeats the application icon: two rounded cards, the back
// one faded into the strip. Vector shapes keep it sharp at any DPI and free the
// window from loading a bitmap before the first frame.
constexpr std::uint32_t kCaptionBrandColor = 0x0078D4u;
constexpr float kCaptionMarkWidthDip = 19.2f;
constexpr float kCaptionMarkHeightDip = 16.0f;
constexpr float kCaptionMarkCardWidthDip = 15.2f;
constexpr float kCaptionMarkCardHeightDip = 12.0f;
constexpr float kCaptionMarkCardRadiusDip = 2.4f;
constexpr float kCaptionMarkCardOffsetDip = 4.0f;
constexpr float kCaptionMarkTextGapDip = 8.0f;

bool IsDarkColor(std::uint32_t color) noexcept {
    const std::uint32_t luminance =
        ((color >> 16) & 0xFFu) * 299u + ((color >> 8) & 0xFFu) * 587u +
        (color & 0xFFu) * 114u;
    return luminance < 128000u;
}

// Accessibility can be told to open every application maximized. Reading it
// once lets the first show land in the maximized state directly, instead of
// presenting a normal sized frame that the system maximizes a moment later.
bool MaximizeOnOpenEnabled() noexcept {
    static const bool enabled = [] {
        DWORD value = 0;
        DWORD size = sizeof(value);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Accessibility",
                L"MaximizeWindowsByDefault",
                RRF_RT_REG_DWORD,
                nullptr,
                &value,
                &size) != ERROR_SUCCESS) {
            return false;
        }
        return value != 0;
    }();
    return enabled;
}

constexpr std::uint32_t kCloseHoverColor = 0xC42B1C;
constexpr std::uint32_t kClosePressedColor = 0x9E2A1E;

// Caption icons live on a 16 unit grid that maps one to one onto the 16 DIP
// frame. The ink follows the native WinUI metrics: a 10 DIP bar and cross, a
// 10 DIP box, and two 8 DIP boxes offset by 2 DIP, all stroked at 1 DIP. A path
// is one DIP shorter than its ink because half a stroke sits on each side.
class CaptionGlyph final : public Element {
public:
    enum class Kind { Minimize, Maximize, Restore, Close };

    static Ref<CaptionGlyph> Create(Kind kind) noexcept {
        return Ref<CaptionGlyph>(new CaptionGlyph(kind));
    }

    void SetKind(Kind kind) noexcept {
        if (kind_ == kind) {
            return;
        }
        kind_ = kind;
        Invalidate();
    }

    void SetColor(std::uint32_t color) noexcept {
        if (color_ == color) {
            return;
        }
        color_ = color;
        Invalidate();
    }

    void SetBackdropColor(std::uint32_t color) noexcept {
        if (backdrop_ == color) {
            return;
        }
        backdrop_ = color;
        Invalidate();
    }

protected:
    Size MeasureOverride(Size) noexcept override {
        return Size{kDisplaySize, kDisplaySize};
    }

    void PaintContent(ID2D1RenderTarget* target) noexcept override {
        ComPtr<ID2D1SolidColorBrush> brush;
        if (target == nullptr ||
            FAILED(target->CreateSolidColorBrush(D2D1::ColorF(color_), brush.GetAddressOf()))) {
            return;
        }
        const float left = bounds_.x + (bounds_.width - kDisplaySize) * 0.5f;
        const float top = bounds_.y + (bounds_.height - kDisplaySize) * 0.5f;
        constexpr float kScale = kDisplaySize / 16.0f;
        const auto x = [&](float value) { return left + value * kScale; };
        const auto y = [&](float value) { return top + value * kScale; };
        constexpr float kStroke = 1.0f;
        switch (kind_) {
            case Kind::Minimize:
                target->DrawLine(
                    D2D1::Point2F(x(3.0f), y(8.0f)),
                    D2D1::Point2F(x(13.0f), y(8.0f)),
                    brush.Get(),
                    kStroke);
                break;
            case Kind::Maximize:
                // 9 DIP path with a 1 DIP stroke: the ink is the 10 DIP box.
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(
                        D2D1::RectF(x(3.5f), y(3.5f), x(12.5f), y(12.5f)),
                        1.5f * kScale,
                        1.5f * kScale),
                    brush.Get(),
                    kStroke);
                break;
            case Kind::Restore: {
                // Two 8 DIP squares offset by 2 DIP, centred as a pair: the
                // front square runs 3..11 and the back one 5..13, so the whole
                // mark spans 3..13 in both axes. Only the outer frame of the
                // back square is kept: the top edge with its full corner and
                // the right edge, which stops one DIP before the bottom.
                //
                // Both open ends end in a quarter disc: its centre sits on the
                // inner edge of the ink and its radius equals the stroke width,
                // so the ink's outer edge curls through a quarter turn and the
                // inner edge stays straight. That keeps the ends from reading
                // as a cut or a bulge.
                const float radius = 1.5f * kScale;
                // The geometry must come from the target's own factory: D2D
                // rejects a path built by a different factory at EndDraw with
                // D2DERR_WRONG_FACTORY, which silently throws away the frame.
                ID2D1Factory* factory = nullptr;
                target->GetFactory(&factory);
                ComPtr<ID2D1PathGeometry> back;
                ComPtr<ID2D1GeometrySink> sink;
                if (factory != nullptr &&
                    SUCCEEDED(factory->CreatePathGeometry(back.GetAddressOf())) &&
                    SUCCEEDED(back->Open(sink.GetAddressOf()))) {
                    sink->BeginFigure(
                        D2D1::Point2F(x(6.5f), y(3.5f)), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddLine(D2D1::Point2F(x(11.0f), y(3.5f)));
                    sink->AddArc(D2D1::ArcSegment(
                        D2D1::Point2F(x(12.5f), y(5.0f)),
                        D2D1::SizeF(radius, radius),
                        0.0f,
                        D2D1_SWEEP_DIRECTION_CLOCKWISE,
                        D2D1_ARC_SIZE_SMALL));
                    sink->AddLine(D2D1::Point2F(x(12.5f), y(9.5f)));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    target->DrawGeometry(back.Get(), brush.Get(), kStroke);

                    const auto fill_quarter_disc =
                        [&](const D2D1_POINT_2F& centre,
                            const D2D1_POINT_2F& from,
                            const D2D1_POINT_2F& to,
                            D2D1_SWEEP_DIRECTION sweep) {
                            ComPtr<ID2D1PathGeometry> disc;
                            ComPtr<ID2D1GeometrySink> disc_sink;
                            if (factory == nullptr ||
                                FAILED(factory->CreatePathGeometry(
                                    disc.GetAddressOf())) ||
                                FAILED(disc->Open(disc_sink.GetAddressOf()))) {
                                return;
                            }
                            disc_sink->BeginFigure(
                                centre, D2D1_FIGURE_BEGIN_FILLED);
                            disc_sink->AddLine(from);
                            disc_sink->AddArc(D2D1::ArcSegment(
                                to,
                                D2D1::SizeF(kScale, kScale),
                                0.0f,
                                sweep,
                                D2D1_ARC_SIZE_SMALL));
                            disc_sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                            disc_sink->Close();
                            target->FillGeometry(disc.Get(), brush.Get());
                        };

                    // Horizontal end: centre on the ink's lower edge, sweeping
                    // from the upper edge round to the left.
                    fill_quarter_disc(
                        D2D1::Point2F(x(6.5f), y(4.0f)),
                        D2D1::Point2F(x(6.5f), y(3.0f)),
                        D2D1::Point2F(x(5.5f), y(4.0f)),
                        D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE);
                    // Vertical end: centre on the ink's left edge, sweeping from
                    // the right edge round to the bottom.
                    fill_quarter_disc(
                        D2D1::Point2F(x(12.0f), y(9.5f)),
                        D2D1::Point2F(x(13.0f), y(9.5f)),
                        D2D1::Point2F(x(12.0f), y(10.5f)),
                        D2D1_SWEEP_DIRECTION_CLOCKWISE);
                }
                target->DrawRoundedRectangle(
                    D2D1::RoundedRect(
                        D2D1::RectF(x(3.5f), y(5.5f), x(10.5f), y(12.5f)),
                        1.5f * kScale,
                        1.5f * kScale),
                    brush.Get(),
                    kStroke);
                break;
            }
            case Kind::Close:
                target->DrawLine(
                    D2D1::Point2F(x(3.5f), y(3.5f)),
                    D2D1::Point2F(x(12.5f), y(12.5f)),
                    brush.Get(),
                    kStroke);
                target->DrawLine(
                    D2D1::Point2F(x(12.5f), y(3.5f)),
                    D2D1::Point2F(x(3.5f), y(12.5f)),
                    brush.Get(),
                    kStroke);
                break;
        }
    }

private:
    explicit CaptionGlyph(Kind kind) noexcept : kind_(kind) {}

    static constexpr float kDisplaySize = 16.0f;
    Kind kind_;
    std::uint32_t color_ = 0xFFFFFFu;
    std::uint32_t backdrop_ = 0x202020u;
};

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
    window->title_ = native_title;

    // CreateWindowExW sizes the native window in physical pixels. The API
    // accepts logical DIPs, so scale the outer window to the DPI of the
    // monitor the new window actually landed on before creating the swap chain
    // or laying out content.
    const UINT dpi = QueryWindowDpi(hwnd);
    int scaled_width = static_cast<int>(
        std::lround(static_cast<double>(width) * DpiScaleFrom(dpi)));
    int scaled_height = static_cast<int>(
        std::lround(static_cast<double>(height) * DpiScaleFrom(dpi)));

    // Windows can open every new window maximized ("Maximize apps on open"),
    // and the requested size then becomes the restore size. Keep that restore
    // state inside the work area, or restoring drops the window under the
    // taskbar and off the screen.
    MONITORINFO monitor_info{};
    monitor_info.cbSize = sizeof(monitor_info);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor_info) != FALSE) {
        const int work_width = static_cast<int>(monitor_info.rcWork.right - monitor_info.rcWork.left);
        const int work_height = static_cast<int>(monitor_info.rcWork.bottom - monitor_info.rcWork.top);
        scaled_width = std::min(scaled_width, work_width);
        scaled_height = std::min(scaled_height, work_height);
    }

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
        ShowWindow(hwnd_, MaximizeOnOpenEnabled() ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
        // The maximized state can also arrive from the shell without the
        // registry hint, so line the frame up with the client the window really
        // got instead of trusting the read alone.
        if (IsZoomed(hwnd_) != FALSE) {
            RECT client{};
            if (GetClientRect(hwnd_, &client) != FALSE) {
                const int width = static_cast<int>(client.right - client.left);
                const int height = static_cast<int>(client.bottom - client.top);
                if (width > 0 && height > 0 &&
                    (width != client_pixel_width_ || height != client_pixel_height_)) {
                    pending_width_ = width;
                    pending_height_ = height;
                    resize_pending_ = true;
                }
            }
            SyncCaptionGlyphs();
        }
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
    hot_caption_ = -1;
    pressed_caption_ = -1;
    caption_maximized_ = false;
    caption_title_ = Ref<Element>();
    caption_mark_back_ = Ref<Element>();
    for (Ref<Element>& cell : caption_cells_) {
        cell = Ref<Element>();
    }
    for (Ref<Element>& glyph : caption_glyphs_) {
        glyph = Ref<Element>();
    }
    if (!custom_title_bar_ || content_.Get() == nullptr) {
        return;
    }
    auto frame = Grid::Create();
    frame->SetRows({PixelLength(kTitleBarHeightDip), StarLength()});

    auto bar = Border::Create();
    bar->SetBorderVisible(false);
    auto row = Grid::Create();
    row->SetColumns({StarLength(), PixelLength(kCaptionButtonWidthDip),
                     PixelLength(kCaptionButtonWidthDip), PixelLength(kCaptionButtonWidthDip)});

    graphics::TextStyle caption_style{};
    caption_style.size = 12.0f;
    caption_style.font_family = L"Segoe UI";

    auto title = Label::Create(title_);
    title->SetTextStyle(caption_style);
    title->SetColor(theme_.text);
    title->SetVerticalAlignment(VerticalAlignment::Center);

    // The application mark leads the caption text the way a native title bar
    // shows the window icon. Both cards share one grid cell; only their offsets
    // differ, which is what produces the stacked look.
    auto mark = Grid::Create();
    mark->SetWidth(kCaptionMarkWidthDip);
    mark->SetHeight(kCaptionMarkHeightDip);
    mark->SetVerticalAlignment(VerticalAlignment::Center);

    auto back_card = Border::Create();
    back_card->SetBorderVisible(false);
    back_card->SetCornerRadius(kCaptionMarkCardRadiusDip);
    back_card->SetBackground(
        BlendCaptionColor(theme_.background, kCaptionBrandColor, 0.35f));
    back_card->SetWidth(kCaptionMarkCardWidthDip);
    back_card->SetHeight(kCaptionMarkCardHeightDip);
    back_card->SetHorizontalAlignment(HorizontalAlignment::Left);
    back_card->SetVerticalAlignment(VerticalAlignment::Top);
    back_card->SetMargin(
        Thickness{kCaptionMarkCardOffsetDip, 0.0f, 0.0f, 0.0f});
    mark->Add(back_card);

    auto front_card = Border::Create();
    front_card->SetBorderVisible(false);
    front_card->SetCornerRadius(kCaptionMarkCardRadiusDip);
    front_card->SetBackground(kCaptionBrandColor);
    front_card->SetWidth(kCaptionMarkCardWidthDip);
    front_card->SetHeight(kCaptionMarkCardHeightDip);
    front_card->SetHorizontalAlignment(HorizontalAlignment::Left);
    front_card->SetVerticalAlignment(VerticalAlignment::Top);
    front_card->SetMargin(
        Thickness{0.0f, kCaptionMarkCardOffsetDip, 0.0f, 0.0f});
    mark->Add(front_card);

    auto lead = StackPanel::Create(kCaptionMarkTextGapDip);
    lead->SetOrientation(Orientation::Horizontal);
    lead->SetVerticalAlignment(VerticalAlignment::Center);
    lead->SetMargin(Thickness{12.0f, 0.0f, 12.0f, 0.0f});
    lead->Add(mark);
    lead->Add(title);
    row->Add(lead);
    caption_title_ = title;
    caption_mark_back_ = back_card;

    const CaptionGlyph::Kind glyph_kinds[3] = {
        CaptionGlyph::Kind::Minimize,
        CaptionGlyph::Kind::Maximize,
        CaptionGlyph::Kind::Close};
    for (int index = 0; index < 3; ++index) {
        auto cell = Border::Create();
        cell->SetBorderVisible(false);
        cell->SetBackground(theme_.background);
        auto glyph = CaptionGlyph::Create(glyph_kinds[index]);
        glyph->SetColor(theme_.text);
        glyph->SetBackdropColor(theme_.background);
        glyph->SetHorizontalAlignment(HorizontalAlignment::Center);
        glyph->SetVerticalAlignment(VerticalAlignment::Center);
        cell->SetChild(glyph);
        cell->SetAttachedProperty(GridColumnProperty(), PropertyValue(index + 1));
        row->Add(cell);
        caption_cells_[index] = cell;
        caption_glyphs_[index] = glyph;
    }

    // The bar only paints the strip background. It has no child, because a
    // Border keeps a 1 DIP inset even when its outline is hidden, which would
    // pull the caption cells 1 DIP away from the right edge. The row is laid
    // out directly in the same grid cell so it spans the full width.
    frame->Add(bar);
    frame->Add(row);

    content_->SetAttachedProperty(GridRowProperty(), PropertyValue(1));
    frame->Add(content_);

    frame_ = frame;
    SyncCaptionGlyphs();
}

void Window::SetCaptionHot(int index) noexcept {
    if (hot_caption_ == index) {
        return;
    }
    hot_caption_ = index;
    UpdateCaptionVisual();
}

void Window::SetCaptionPressed(int index) noexcept {
    if (pressed_caption_ == index) {
        return;
    }
    pressed_caption_ = index;
    UpdateCaptionVisual();
}

void Window::UpdateCaptionVisual() noexcept {
    if (caption_cells_[0].Get() == nullptr) {
        return;
    }
    const bool dark = IsDarkColor(theme_.background);
    const std::uint32_t overlay = dark ? 0xFFFFFFu : 0x000000u;
    for (int index = 0; index < 3; ++index) {
        const bool hovered = hot_caption_ == index;
        const bool pressed = pressed_caption_ == index;
        std::uint32_t fill = theme_.background;
        if (index == 2) {
            if (pressed) {
                fill = kClosePressedColor;
            } else if (hovered) {
                fill = kCloseHoverColor;
            }
        } else if (pressed) {
            fill = BlendCaptionColor(theme_.background, overlay, 0.10f);
        } else if (hovered) {
            fill = BlendCaptionColor(theme_.background, overlay, 0.06f);
        }
        static_cast<Border*>(caption_cells_[index].Get())->SetBackground(fill);
        static_cast<CaptionGlyph*>(caption_glyphs_[index].Get())->SetBackdropColor(fill);
        const std::uint32_t glyph_color =
            index == 2 && (hovered || pressed) ? 0xFFFFFFu : theme_.text;
        static_cast<CaptionGlyph*>(caption_glyphs_[index].Get())->SetColor(glyph_color);
    }
    static_cast<Label*>(caption_title_.Get())->SetColor(theme_.text);
    if (caption_mark_back_.Get() != nullptr) {
        static_cast<Border*>(caption_mark_back_.Get())
            ->SetBackground(BlendCaptionColor(
                theme_.background, kCaptionBrandColor, 0.35f));
    }
}

void Window::SyncCaptionGlyphs() noexcept {
    if (caption_glyphs_[1].Get() == nullptr || hwnd_ == nullptr) {
        return;
    }
    const bool maximized = IsZoomed(hwnd_) != FALSE;
    if (maximized == caption_maximized_) {
        return;
    }
    caption_maximized_ = maximized;
    static_cast<CaptionGlyph*>(caption_glyphs_[1].Get())
        ->SetKind(maximized ? CaptionGlyph::Kind::Restore : CaptionGlyph::Kind::Maximize);
}

int Window::CaptionIndexAt(int screen_x, int screen_y) const noexcept {
    const LRESULT hit = CustomFrameHitTest(screen_x, screen_y);
    if (hit == HTMINBUTTON) {
        return 0;
    }
    if (hit == HTMAXBUTTON) {
        return 1;
    }
    if (hit == HTCLOSE) {
        return 2;
    }
    return -1;
}

void Window::FinishCaptionPress() noexcept {
    if (pressed_caption_ < 0) {
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    const int released = pressed_caption_;
    const int hit = CaptionIndexAt(cursor.x, cursor.y);
    SetCaptionPressed(-1);
    SetCaptionHot(hit);
    if (hwnd_ != nullptr && GetCapture() == hwnd_) {
        ReleaseCapture();
    }
    if (hwnd_ == nullptr || hit != released) {
        return;
    }
    if (released == 0) {
        ShowWindow(hwnd_, SW_MINIMIZE);
    } else if (released == 1) {
        ShowWindow(hwnd_, IsZoomed(hwnd_) != FALSE ? SW_RESTORE : SW_MAXIMIZE);
    } else {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }
}

LRESULT Window::CustomFrameHitTest(int screen_x, int screen_y) const noexcept {
    if (hwnd_ == nullptr) {
        return HTCLIENT;
    }
    RECT window_rect{};
    GetWindowRect(hwnd_, &window_rect);
    const float scale = DpiScaleFrom(QueryWindowDpi(hwnd_));
    const int frame = static_cast<int>(kResizeBorderDip * scale + 0.5f);
    const int frame_x = frame;
    const int frame_y = frame;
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
    UpdateCaptionVisual();
    RenderFrame();
}

const Theme& Window::GetTheme() const noexcept {
    return theme_;
}

HWND Window::Handle() const noexcept {
    return hwnd_;
}

}  // namespace nopeui
