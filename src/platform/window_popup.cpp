#include "nopeui/platform/window.h"

#include "host/overlay_root.h"
#include "present/window_graphics.h"
#include "window_internal.h"

namespace nopeui {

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

}  // namespace nopeui
