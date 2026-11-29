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
#include "window_internal.h"

namespace nopeui {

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

}  // namespace nopeui
