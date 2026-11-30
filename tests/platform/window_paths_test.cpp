#include "../test_check.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <Windows.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "nopeui/controls/border.h"
#include "nopeui/controls/button.h"
#include "nopeui/controls/context_menu.h"
#include "nopeui/controls/label.h"
#include "nopeui/controls/stack_panel.h"
#include "nopeui/controls/text_box.h"
#include "nopeui/controls/tooltip.h"
#include "nopeui/layout/style.h"
#include "nopeui/platform/window.h"
#include "nopeui/theme/theme.h"

namespace {

// Message and timer ids owned by the window implementation. The test drives
// them directly so the branches behind real input do not depend on the mouse.
constexpr UINT_PTR kCommitTimerId = 1;
constexpr UINT_PTR kLiveResizeTimerId = 2;
constexpr UINT_PTR kResizeSettleTimerId = 3;
constexpr UINT_PTR kToolTipTimerId = 4;
constexpr UINT_PTR kFrameRetryTimerId = 5;
constexpr UINT kClosePopupMessage = WM_APP + 7;
constexpr UINT kRecreateGraphicsMessage = WM_APP + 8;

void PumpMessages() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

LPARAM PackPoint(int x, int y) {
    return MAKELPARAM(static_cast<WORD>(x), static_cast<WORD>(y));
}

LONG ToPixel(float dip, float scale) {
    return static_cast<LONG>(std::lround(static_cast<double>(dip) * scale));
}

nopeui::Point MakePoint(float x, float y) {
    return nopeui::Point{x, y};
}

nopeui::Point CenterOf(const nopeui::Element& element) {
    const nopeui::Rect bounds = element.Bounds();
    return MakePoint(
        bounds.x + bounds.width / 2.0f,
        bounds.y + bounds.height / 2.0f);
}

void SendMouseMessage(
    HWND hwnd,
    UINT message,
    nopeui::Point point,
    float scale,
    WPARAM buttons = 0) {
    SendMessageW(
        hwnd,
        message,
        buttons,
        PackPoint(ToPixel(point.x, scale), ToPixel(point.y, scale)));
}

void SendWheel(HWND hwnd, nopeui::Point point, int delta, float scale) {
    POINT native{ToPixel(point.x, scale), ToPixel(point.y, scale)};
    ClientToScreen(hwnd, &native);
    const WPARAM wheel = MAKEWPARAM(0, static_cast<WORD>(static_cast<short>(delta)));
    SendMessageW(hwnd, WM_MOUSEWHEEL, wheel, PackPoint(native.x, native.y));
}

void ClickAt(HWND hwnd, nopeui::Point point, float scale) {
    SendMouseMessage(hwnd, WM_MOUSEMOVE, point, scale);
    SendMouseMessage(hwnd, WM_LBUTTONDOWN, point, scale, MK_LBUTTON);
    SendMouseMessage(hwnd, WM_LBUTTONUP, point, scale);
}

RECT WindowRectOf(HWND hwnd, int grow) {
    RECT rect{};
    GetWindowRect(hwnd, &rect);
    rect.right += grow;
    rect.bottom += grow;
    return rect;
}

}  // namespace

int main() {
    // A freshly linked binary pays the first device, composition and glyph
    // setup again, which is what the generous ctest budget covers. Printing the
    // elapsed time keeps that cost visible in the test log.
    const ULONGLONG started = GetTickCount64();
    auto created = nopeui::Window::Create(800, 600, u"NopeUI Window Paths Test");
    if (!created.ok()) {
        return 1;
    }
    auto window = std::move(created).value();
    // Software rendering keeps the D3D device out of the picture. This test is
    // about window message plumbing, and a desktop that drops the device midway
    // would freeze the frame counter and stall the recreate for the rest of the
    // run.
    window->SetSoftwareRender(true);

    // Synchronous commits keep the frame and commit counters moving per call.
    window->SetAsyncCommit(false);
    window->SetCommitThrottle(false);

    // A popup needs something to show and something to anchor over, so an empty
    // request and a close without a popup are both no-ops.
    window->ShowPopup(nopeui::Ref<nopeui::Element>(), MakePoint(10.0f, 10.0f));
    NOPEUI_CHECK(!window->HasPopup());
    window->ClosePopup();
    NOPEUI_CHECK(!window->HasPopup());

    auto header = nopeui::Label::Create(L"Header");
    auto button = nopeui::Button::Create(L"Action");
    auto input = nopeui::TextBox::Create(L"seed");
    input->SetWidth(240.0f);
    input->SetHeight(28.0f);
    auto tip_owner = nopeui::Label::Create(L"Tip owner");
    nopeui::ToolTipService::SetToolTip(tip_owner.Get(), L"Tooltip body");

    auto menu = nopeui::ContextMenu::Create();
    button->SetContextMenu(menu);

    auto panel = nopeui::StackPanel::Create(8.0f);
    panel->Add(header);
    panel->Add(button);
    panel->Add(input);
    panel->Add(tip_owner);

    const std::uint64_t frames_before_content = window->FrameCount();
    window->SetContent(panel);
    NOPEUI_CHECK(window->Content() == panel.Get());
    NOPEUI_CHECK(window->FrameCount() > frames_before_content);
    NOPEUI_CHECK(!window->HasPopup());

    // The composition surface count while the window is still hidden: forced
    // counts in range override the area-based selection, others fall back.
    window->SetAsyncCommit(true);
    window->SetDiagnosticAsyncSurfaces(2);
    NOPEUI_CHECK(window->DiagnosticAsyncSurfaceCount() == 2);
    window->SetDiagnosticAsyncSurfaces(3);
    NOPEUI_CHECK(window->DiagnosticAsyncSurfaceCount() == 3);
    window->SetDiagnosticAsyncSurfaces(1);
    NOPEUI_CHECK(window->DiagnosticAsyncSurfaceCount() >= 2);
    window->SetDiagnosticAsyncSurfaces(0);
    window->SetAsyncCommit(false);
    window->SetCommitThrottle(false);

    // Visibility.
    NOPEUI_CHECK(!window->IsVisible());
    window->Show();
    NOPEUI_CHECK(window->IsVisible());
    window->Hide();
    NOPEUI_CHECK(!window->IsVisible());
    window->Show();
    NOPEUI_CHECK(window->IsVisible());

    const float scale = window->DpiScale();
    const nopeui::Point button_point = CenterOf(*button);
    const nopeui::Point input_point = CenterOf(*input);
    const nopeui::Point header_point = CenterOf(*header);
    const nopeui::Point tip_point = CenterOf(*tip_owner);

    // Pointer hover enters, stays and leaves elements. Park the pointer away
    // from the owners first: the real cursor can already sit on one of them, and
    // then a synthetic move to the same spot enters nothing. The tooltip timer
    // only arms after the pointer entered an owner, so a popup from that timer
    // proves the hover path ran without depending on a composited frame.
    SendMouseMessage(
        window->Handle(), WM_MOUSEMOVE, MakePoint(780.0f, 580.0f), scale);
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_MOUSEMOVE, MakePoint(795.0f, 595.0f), scale);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, header_point, scale);
    SendMouseMessage(window->Handle(), WM_MOUSELEAVE, header_point, scale);

    // Click focuses the focusable control under the pointer.
    ClickAt(window->Handle(), button_point, scale);
    NOPEUI_CHECK(window->FocusedElement() == button.Get());
    ClickAt(window->Handle(), input_point, scale);
    NOPEUI_CHECK(window->FocusedElement() == input.Get());
    // Holding a button captures the pointer, so moves follow the pressed
    // element instead of the element under the cursor.
    SendMouseMessage(
        window->Handle(), WM_LBUTTONDOWN, button_point, scale, MK_LBUTTON);
    NOPEUI_CHECK(window->FocusedElement() == button.Get());
    SendMouseMessage(
        window->Handle(), WM_MOUSEMOVE, header_point, scale, MK_LBUTTON);
    SendMouseMessage(window->Handle(), WM_LBUTTONUP, header_point, scale);


    // Keyboard, character and focus traversal paths.
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_RETURN, 0);
    SendMessageW(window->Handle(), WM_KEYUP, VK_RETURN, 0);
    SendMessageW(window->Handle(), WM_CHAR, static_cast<WPARAM>(L'a'), 0);
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_TAB, 0);
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_TAB, 0);
    NOPEUI_CHECK(window->FocusedElement() != nullptr);
    window->FocusFromAccessibility(button.Get());
    NOPEUI_CHECK(window->FocusedElement() == button.Get());
    window->FocusFromAccessibility(nullptr);
    NOPEUI_CHECK(window->FocusedElement() == nullptr);

    // Losing keyboard focus with nothing focused leaves the state alone.
    SendMessageW(window->Handle(), WM_KILLFOCUS, 0, 0);
    NOPEUI_CHECK(window->FocusedElement() == nullptr);
    SendMessageW(window->Handle(), WM_SETFOCUS, 0, 0);

    // IME callbacks reach the focused element and the composition window.
    window->FocusFromAccessibility(input.Get());
    SendMessageW(window->Handle(), WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(window->Handle(), WM_IME_COMPOSITION, 0, GCS_COMPSTR);
    SendMessageW(window->Handle(), WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    SendMessageW(window->Handle(), WM_IME_ENDCOMPOSITION, 0, 0);

    // Theme switches repaint and refresh theme resources.
    window->SetTheme(nopeui::DarkTheme());
    NOPEUI_CHECK(window->GetTheme().background == nopeui::DarkTheme().background);
    window->SetTheme(nopeui::HighContrastTheme());
    NOPEUI_CHECK(window->GetTheme().accent == nopeui::HighContrastTheme().accent);
    window->SetTheme(nopeui::LightTheme());
    NOPEUI_CHECK(window->GetTheme().text == nopeui::LightTheme().text);

    // A style sheet is applied to the tree and can be dropped again.
    auto label_style = nopeui::Style::Create();
    label_style->SetTargetType(L"Label");
    label_style->Set(L"Color", nopeui::PropertyValue(std::uint32_t{0x112233}));
    auto sheet = nopeui::StyleSheet::Create();
    sheet->Add(label_style);
    window->SetStyleSheet(sheet);
    NOPEUI_CHECK(window->GetStyleSheet() == sheet.Get());
    window->SetStyleSheet(nopeui::Ref<nopeui::StyleSheet>());
    NOPEUI_CHECK(window->GetStyleSheet() == nullptr);

    // Offscreen software rendering uses the same scene as the GPU path.
    window->SetSoftwareRender(true);
    NOPEUI_CHECK(window->IsSoftwareRender());
    window->RenderFrame();
    window->SetSoftwareRender(true);
    window->SetSoftwareRender(false);
    NOPEUI_CHECK(!window->IsSoftwareRender());

    // Diagnostic load feeds the placeholder scene used by benchmarks.
    std::vector<std::wstring> rows{L"row 0", L"row 1", L"row 2"};
    window->SetDiagnosticLoad(64, 4, true);
    window->SetDiagnosticScroll(-12.5f);
    window->SetDiagnosticTextList(rows, 20.0f, true);
    window->RenderFrame();
    window->SetDiagnosticTextList(rows, 20.0f, false);
    window->SetDiagnosticScroll(3.0f);
    window->RenderFrame();
    window->SetDiagnosticLoad(0, 0, false);

    // Flip-model swap chain path, then back to the composition surfaces.
    window->SetAsyncCommit(true);
    window->SetDiagnosticFlipModel(true);
    NOPEUI_CHECK(window->IsDiagnosticFlipModel());
    window->RenderFrame();
    window->Present();
    window->SetDiagnosticFlipModel(false);
    NOPEUI_CHECK(!window->IsDiagnosticFlipModel());

    // Resizing across the 2560x1600 area boundary switches the surface count.
    NOPEUI_CHECK(
        SetWindowPos(
            window->Handle(),
            nullptr,
            0,
            0,
            2000,
            1200,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE);
    window->RenderFrame();
    NOPEUI_CHECK(
        SetWindowPos(
            window->Handle(),
            nullptr,
            0,
            0,
            2700,
            1800,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE);
    window->RenderFrame();

    // Timers cover the frame retry and commit hooks.
    SendMessageW(window->Handle(), WM_TIMER, kFrameRetryTimerId, 0);
    SendMessageW(window->Handle(), WM_TIMER, kCommitTimerId, 0);

    // Interactive resize: enter, stretch, ticking timer, leave.
    SendMessageW(window->Handle(), WM_ENTERSIZEMOVE, 0, 0);
    RECT proposed = WindowRectOf(window->Handle(), 160);
    SendMessageW(window->Handle(), WM_SIZING, WMSZ_BOTTOMRIGHT,
        reinterpret_cast<LPARAM>(&proposed));
    SendMessageW(window->Handle(), WM_TIMER, kLiveResizeTimerId, 0);
    SendMessageW(window->Handle(), WM_SIZING, WMSZ_BOTTOM,
        reinterpret_cast<LPARAM>(&proposed));
    SendMessageW(window->Handle(), WM_EXITSIZEMOVE, 0, 0);
    SendMessageW(window->Handle(), WM_PAINT, 0, 0);
    SendMessageW(window->Handle(), WM_TIMER, kResizeSettleTimerId, 0);
    NOPEUI_CHECK(window->LastResizeMilliseconds() >= 0.0);
    window->RenderFrame();

    // A sizing that proposes the size the window already has is dropped. Sent
    // twice so a pending resize from the drag above is consumed first and the
    // early return runs either way, instead of depending on where the drag
    // happened to end.
    RECT unchanged = WindowRectOf(window->Handle(), 0);
    SendMessageW(window->Handle(), WM_SIZING, WMSZ_BOTTOMRIGHT,
        reinterpret_cast<LPARAM>(&unchanged));
    SendMessageW(window->Handle(), WM_SIZING, WMSZ_BOTTOMRIGHT,
        reinterpret_cast<LPARAM>(&unchanged));

    // A proposal smaller than the borders leaves no client area, so the sizing
    // is ignored instead of asking for a zero-sized surface.
    RECT tiny{0, 0, 4, 4};
    SendMessageW(window->Handle(), WM_SIZING, WMSZ_BOTTOMRIGHT,
        reinterpret_cast<LPARAM>(&tiny));

    // Border drags use the same live-resize entry as the caption buttons.
    SendMessageW(window->Handle(), WM_NCLBUTTONDOWN, HTLEFT, 0);
    SendMessageW(window->Handle(), WM_TIMER, kLiveResizeTimerId, 0);
    SendMessageW(window->Handle(), WM_EXITSIZEMOVE, 0, 0);

    // A capture change ends a press instead of activating the control.
    SendMouseMessage(
        window->Handle(), WM_LBUTTONDOWN, button_point, scale, MK_LBUTTON);
    SendMessageW(window->Handle(), WM_CAPTURECHANGED, 0, 0);


    // Wheel input reaches the element under the pointer.
    SendWheel(window->Handle(), input_point, WHEEL_DELTA, scale);
    SendWheel(window->Handle(), input_point, 0, scale);
    SendWheel(window->Handle(), MakePoint(790.0f, 590.0f), -WHEEL_DELTA, scale);

    // Tooltip timer opens and the pointer leaving the layer closes it.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    // Leaving the owner before the timer fires kills the armed timer, which is
    // the only way the kill branch runs; without this move it depends on which
    // hover arrives first and the coverage shifts between runs.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, header_point, scale);
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_MOUSEMOVE, MakePoint(795.0f, 595.0f), scale);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // A focused element survives a popup and comes back after the close.
    window->FocusFromAccessibility(input.Get());
    window->ShowPopup(nopeui::ToolTip::Create(L"Anchored tip"), MakePoint(40.0f, 40.0f));
    NOPEUI_CHECK(window->HasPopup());
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_ESCAPE, 0);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());
    NOPEUI_CHECK(window->FocusedElement() == input.Get());

    // Closing a popup without focus inside the content clears the focus.
    window->ShowPopup(nopeui::ToolTip::Create(L"Second tip"), MakePoint(60.0f, 60.0f));
    NOPEUI_CHECK(window->HasPopup());
    window->ClosePopup();
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // Replacing an open popup closes the old one first instead of stacking.
    window->ShowPopup(nopeui::ToolTip::Create(L"Kept tip"), MakePoint(100.0f, 100.0f));
    NOPEUI_CHECK(window->HasPopup());
    window->ShowPopup(nopeui::ToolTip::Create(L"Replacing tip"), MakePoint(120.0f, 120.0f));
    NOPEUI_CHECK(window->HasPopup());

    // A null popup request is ignored and leaves the open popup alone.
    window->ShowPopup(nopeui::Ref<nopeui::Element>(), MakePoint(0.0f, 0.0f));
    NOPEUI_CHECK(window->HasPopup());
    window->ClosePopup();
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // A popup shown while the tooltip timer is pending cancels the timer.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, MakePoint(795.0f, 595.0f), scale);
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    window->ShowPopup(nopeui::ToolTip::Create(L"Direct tip"), MakePoint(30.0f, 30.0f));
    NOPEUI_CHECK(window->HasPopup());
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    PumpMessages();
    window->ClosePopup();
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // A tooltip popup yields to either mouse button, and a plain popup is
    // closed instead of replaced.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_LBUTTONDOWN, tip_point, scale, MK_LBUTTON);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());
    SendMouseMessage(window->Handle(), WM_LBUTTONUP, tip_point, scale);

    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, tip_point, scale);
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_RBUTTONDOWN, tip_point, scale, MK_RBUTTON);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    window->ShowPopup(
        nopeui::ToolTip::Create(L"Plain popup"), MakePoint(40.0f, 40.0f));
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_RBUTTONDOWN, MakePoint(790.0f, 590.0f), scale,
        MK_RBUTTON);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());
    window->ClosePopup();

    // A wheel outside an open popup dismisses it before it scrolls anything.
    window->ShowPopup(
        nopeui::ToolTip::Create(L"Wheel popup"), MakePoint(40.0f, 40.0f));
    NOPEUI_CHECK(window->HasPopup());
    SendWheel(window->Handle(), MakePoint(790.0f, 590.0f), -WHEEL_DELTA, scale);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // A hover without a tooltip leaves the pending timer with nothing to show.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, header_point, scale);
    SendMessageW(window->Handle(), WM_TIMER, kToolTipTimerId, 0);
    NOPEUI_CHECK(!window->HasPopup());

    // Right click opens the context menu of the hit element.
    SendMouseMessage(window->Handle(), WM_MOUSEMOVE, button_point, scale);
    SendMouseMessage(window->Handle(), WM_RBUTTONDOWN, button_point, scale, MK_RBUTTON);
    NOPEUI_CHECK(window->HasPopup());
    SendMouseMessage(
        window->Handle(), WM_LBUTTONDOWN, MakePoint(790.0f, 590.0f), scale,
        MK_LBUTTON);
    SendMouseMessage(
        window->Handle(), WM_LBUTTONUP, MakePoint(790.0f, 590.0f), scale);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());

    // A popup also closes when the window loses keyboard focus.
    window->ShowPopup(nopeui::ToolTip::Create(L"Third tip"), MakePoint(80.0f, 80.0f));
    NOPEUI_CHECK(window->HasPopup());
    SendMessageW(window->Handle(), WM_KILLFOCUS, 0, 0);
    PumpMessages();
    NOPEUI_CHECK(!window->HasPopup());
    SendMessageW(window->Handle(), WM_SETFOCUS, 0, 0);
    SendMessageW(window->Handle(), WM_PAINT, 0, 0);

    // Keys and characters without a focused element stop at the window, and a
    // key the control ignores walks up the tree to the panel.
    window->FocusFromAccessibility(nullptr);
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_F5, 0);
    SendMessageW(window->Handle(), WM_CHAR, static_cast<WPARAM>(L'z'), 0);
    SendMessageW(window->Handle(), WM_IME_STARTCOMPOSITION, 0, 0);
    window->FocusFromAccessibility(input.Get());
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_F5, 0);
    SendMessageW(window->Handle(), WM_KEYUP, VK_F5, 0);

    // Shift and Tab wrap backwards from the first stop to the last one.
    window->FocusFromAccessibility(button.Get());
    {
        BYTE state[256] = {};
        ::GetKeyboardState(state);
        const BYTE saved_shift = state[VK_SHIFT];
        state[VK_SHIFT] = 0x80;
        ::SetKeyboardState(state);
        SendMessageW(window->Handle(), WM_KEYDOWN, VK_TAB, 0);
        state[VK_SHIFT] = saved_shift;
        ::SetKeyboardState(state);
    }
    NOPEUI_CHECK(window->FocusedElement() == input.Get());

    // A tree without any focusable element leaves the focus nowhere.
    auto empty_panel = nopeui::StackPanel::Create(0.0f);
    window->SetContent(empty_panel);
    SendMessageW(window->Handle(), WM_KEYDOWN, VK_TAB, 0);
    NOPEUI_CHECK(window->FocusedElement() == nullptr);
    window->SetContent(panel);
    window->FocusFromAccessibility(nullptr);

    // Clearing and replacing content rebuilds the overlay root.
    window->SetContent(nopeui::Ref<nopeui::Element>());
    NOPEUI_CHECK(window->Content() == nullptr);
    window->SetContent(panel);
    NOPEUI_CHECK(window->Content() == panel.Get());

    // The recreate-graphics message rebuilds the device after a resize.
    SendMessageW(window->Handle(), WM_SIZE, SIZE_RESTORED, PackPoint(700, 500));
    SendMessageW(window->Handle(), WM_PAINT, 0, 0);
    SendMessageW(window->Handle(), kRecreateGraphicsMessage, 0, 0);
    NOPEUI_CHECK(window->Handle() != nullptr);
    window->RenderFrame();

    // Empty dirty rectangles are ignored, kept as a guard against regressions.
    window->RenderFrame(nopeui::Rect{0.0f, 0.0f, 0.0f, 10.0f});
    window->RenderFrame(nopeui::Rect{0.0f, 0.0f, 10.0f, 0.0f});
    window->Present();

    window->Close();
    NOPEUI_CHECK(window->Handle() == nullptr);

    auto loop = nopeui::RunMessageLoop();
    if (!loop.ok()) {
        return 1;
    }
    NOPEUI_CHECK(loop.value() == 0);
    std::fprintf(stderr, "window paths: %llu ms\n",
        static_cast<unsigned long long>(GetTickCount64() - started));
    return 0;
}


