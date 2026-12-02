#include "nopeui/platform/window.h"

#include <windowsx.h>

#include <mutex>

#include "nopeui/a11y/automation.h"

#include "host/overlay_root.h"
#include "present/detail.h"
#include "window_internal.h"

namespace nopeui {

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
                window->SetCaptionPressed(-1);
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

        case WM_GETMINMAXINFO:
            break;

        case WM_NCCALCSIZE:
            if (window != nullptr && window->IsCustomTitleBar() && wparam == TRUE && lparam != 0) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lparam);
                // Keep the system frame outside the client, but drop the native
                // caption so the custom title strip is the top of the client.
                // A maximized frame then lands its client exactly on the work
                // area, which keeps the caption buttons on screen.
                const UINT dpi = GetDpiForWindow(hwnd);
                const int frame_x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) +
                                    GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                const int frame_y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
                                    GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                params->rgrc[0].left += frame_x;
                params->rgrc[0].right -= frame_x;
                params->rgrc[0].top += frame_y;
                params->rgrc[0].bottom -= frame_y;
                return 0;
            }
            break;

        case WM_NCHITTEST:
            if (window != nullptr && window->IsCustomTitleBar()) {
                const LRESULT hit = window->CustomFrameHitTest(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
                if (hit != HTCLIENT) {
                    return hit;
                }
            }
            // The frame border and everything below the title strip stay with
            // the system, so the resize band sits outside the client area.
            break;

        case WM_NCLBUTTONDOWN:
            if (window != nullptr) {
                if (wparam == HTMINBUTTON) {
                    window->SetCaptionPressed(0);
                    SetCapture(hwnd);
                    return 0;
                }
                if (wparam == HTMAXBUTTON) {
                    window->SetCaptionPressed(1);
                    SetCapture(hwnd);
                    return 0;
                }
                if (wparam == HTCLOSE) {
                    window->SetCaptionPressed(2);
                    SetCapture(hwnd);
                    return 0;
                }
                if (wparam >= HTLEFT && wparam <= HTBOTTOMRIGHT) {
                    window->BeginLiveResize();
                }
            }
            break;

        case WM_NCLBUTTONUP:
            if (window != nullptr && window->pressed_caption_ >= 0) {
                // The frame has no system caption, so DefWindowProc will not run
                // the caption commands; the press is completed here.
                window->FinishCaptionPress();
                return 0;
            }
            break;

        case WM_CANCELMODE:
            // A lost capture (Alt+Tab, a modal switch) must not leave a caption
            // cell painted as pressed.
            if (window != nullptr) {
                window->SetCaptionPressed(-1);
                window->SetCaptionHot(-1);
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
                window->SyncCaptionGlyphs();
            }
            return 0;

        case WM_NCMOUSEMOVE: {
            if (window != nullptr && window->IsCustomTitleBar()) {
                int index = -1;
                if (wparam == HTMINBUTTON) {
                    index = 0;
                } else if (wparam == HTMAXBUTTON) {
                    index = 1;
                } else if (wparam == HTCLOSE) {
                    index = 2;
                }
                window->SetCaptionHot(index);
                if (!window->nc_mouse_tracked_) {
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd, 0};
                    if (TrackMouseEvent(&track) != FALSE) {
                        window->nc_mouse_tracked_ = true;
                    }
                }
            }
            break;
        }

        case WM_NCMOUSELEAVE:
            if (window != nullptr) {
                window->nc_mouse_tracked_ = false;
                window->SetCaptionHot(-1);
                window->SetCaptionPressed(-1);
            }
            break;

        case WM_NCPAINT:
            if (window != nullptr && window->IsCustomTitleBar()) {
                // Dropping the compositor border leaves the frame band showing
                // whatever sits behind the window, so the band is filled here
                // with the window background instead.
                HDC device = GetWindowDC(hwnd);
                if (device != nullptr) {
                    // The update region only covers the band the system asked
                    // for; every side is painted, so the clip is cleared first.
                    SelectClipRgn(device, nullptr);
                    RECT window_rect{};
                    GetWindowRect(hwnd, &window_rect);
                    const int width = window_rect.right - window_rect.left;
                    const int height = window_rect.bottom - window_rect.top;
                    const UINT dpi = GetDpiForWindow(hwnd);
                    const int frame_x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) +
                                        GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                    const int frame_y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
                                        GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                    const std::uint32_t colour = window->GetTheme().background;
                    HBRUSH brush = CreateSolidBrush(RGB(
                        (colour >> 16) & 0xFFu, (colour >> 8) & 0xFFu, colour & 0xFFu));
                    if (brush != nullptr) {
                        const RECT bands[4] = {
                            {0, 0, width, frame_y},
                            {0, height - frame_y, width, height},
                            {0, frame_y, frame_x, height - frame_y},
                            {width - frame_x, frame_y, width, height - frame_y},
                        };
                        for (const RECT& band : bands) {
                            FillRect(device, &band, brush);
                        }
                        DeleteObject(brush);
                    }
                    ReleaseDC(hwnd, device);
                }
                return 0;
            }
            break;

        case WM_ERASEBKGND:
            return 1;

        case WM_SETCURSOR:
            // The client area shape follows the element under the pointer, or
            // the element holding the pointer through a drag.
            if (window != nullptr && LOWORD(lparam) == HTCLIENT) {
                window->ApplyCursor();
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE:
            if (window != nullptr) {
                // Captured caption drags arrive as client moves; keep the cell
                // feedback following the cursor instead of the old hit code.
                if (window->pressed_caption_ >= 0) {
                    POINT cursor{};
                    GetCursorPos(&cursor);
                    window->SetCaptionHot(window->CaptionIndexAt(cursor.x, cursor.y));
                    return 0;
                }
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
                // The caption press already ran from WM_NCLBUTTONDOWN; a second
                // client press must not reach the element tree.
                if (window->pressed_caption_ >= 0) {
                    return 0;
                }
                window->OnMouseDown(window->ToClientDip(
                    GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)));
                SetCapture(hwnd);
            }
            return 0;

        case WM_LBUTTONUP:
            if (window != nullptr) {
                // While a caption button holds the capture, the release arrives
                // here instead of as WM_NCLBUTTONUP, so it has to be finished
                // before the element tree sees it.
                if (window->pressed_caption_ >= 0) {
                    window->FinishCaptionPress();
                    return 0;
                }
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
                window->OnImeMessage(lparam);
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
            if (window != nullptr && wparam == kCaretBlinkTimerId) {
                window->OnCaretBlinkTimer();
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

