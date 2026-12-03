#include "nopeui/controls/content_dialog.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <wrl/client.h>

#include <algorithm>
#include <utility>

#include "nopeui/graphics/text.h"
#include "nopeui/theme/corner_radius.h"
#include "nopeui/theme/theme.h"

namespace nopeui {

using Microsoft::WRL::ComPtr;

namespace {

constexpr float kCardMaxWidth = 440.0f;
constexpr float kCardMinWidth = 240.0f;
constexpr float kCardPadding = 24.0f;
constexpr float kTitleGap = 12.0f;
constexpr float kButtonGap = 8.0f;
constexpr float kButtonHeight = 32.0f;
constexpr float kButtonMinWidth = 88.0f;
constexpr float kButtonPadding = 16.0f;
constexpr float kCardCorner = 8.0f;
constexpr float kScrimAlpha = 0.45f;

graphics::TextStyle TitleStyle() noexcept {
    graphics::TextStyle style;
    style.size = 18.0f;
    style.bold = true;
    return style;
}

graphics::TextStyle MessageStyle() noexcept {
    graphics::TextStyle style;
    style.size = 13.0f;
    style.wrap = true;
    return style;
}

graphics::TextStyle ButtonStyle() noexcept {
    graphics::TextStyle style;
    style.size = 13.0f;
    return style;
}

}  // namespace

Ref<ContentDialog> ContentDialog::Create() noexcept {
    Ref<ContentDialog> dialog(new ContentDialog());
    dialog->message_style_ = MessageStyle();
    dialog->title_style_ = TitleStyle();
    dialog->button_style_ = ButtonStyle();
    return dialog;
}

void ContentDialog::SetTitle(std::wstring text) noexcept {
    title_ = std::move(text);
    RebuildRuns();
    InvalidateLayout();
}

void ContentDialog::SetMessage(std::wstring text) noexcept {
    message_ = std::move(text);
    RebuildRuns();
    InvalidateLayout();
}

void ContentDialog::SetMessageTextStyle(graphics::TextStyle style) noexcept {
    if (message_style_ == style) {
        return;
    }
    message_style_ = std::move(style);
    RebuildRuns();
    InvalidateLayout();
}

void ContentDialog::SetTitleTextStyle(graphics::TextStyle style) noexcept {
    if (title_style_ == style) {
        return;
    }
    title_style_ = std::move(style);
    RebuildRuns();
    InvalidateLayout();
}

void ContentDialog::SetButtonTextStyle(graphics::TextStyle style) noexcept {
    if (button_style_ == style) {
        return;
    }
    button_style_ = std::move(style);
    // The footer runs are built while painting, so a relayout is enough.
    InvalidateLayout();
}

void ContentDialog::SetPrimaryButtonText(std::wstring text) noexcept {
    primary_text_ = std::move(text);
    InvalidateLayout();
}

void ContentDialog::SetSecondaryButtonText(std::wstring text) noexcept {
    secondary_text_ = std::move(text);
    InvalidateLayout();
}

void ContentDialog::SetCloseButtonText(std::wstring text) noexcept {
    close_text_ = std::move(text);
    InvalidateLayout();
}

void ContentDialog::RebuildRuns() noexcept {
    title_run_.reset();
    message_run_.reset();
    if (!title_.empty()) {
        auto run = graphics::TextRun::Create(title_, title_style_);
        if (run.ok()) {
            title_run_ = std::move(run.value());
        }
    }
    if (!message_.empty()) {
        auto run = graphics::TextRun::Create(
            message_,
            message_style_,
            kCardMaxWidth - kCardPadding * 2.0f);
        if (run.ok()) {
            message_run_ = std::move(run.value());
        }
    }
}

float ContentDialog::CardWidth(Size available) const noexcept {
    return std::max(
        kCardMinWidth,
        std::min(kCardMaxWidth, available.width - kCardPadding * 2.0f));
}

float ContentDialog::CardHeight(float card_width) const noexcept {
    float height = kCardPadding;
    if (title_run_ != nullptr) {
        height += title_run_->Measure().height + kTitleGap;
    }
    if (message_run_ != nullptr) {
        height += message_run_->Measure().height;
    }
    height += kCardPadding + kButtonHeight;
    (void)card_width;
    return height;
}

Size ContentDialog::MeasureOverride(Size available) noexcept {
    return available;
}

void ContentDialog::AddButton(
    ContentDialogResult result,
    const std::wstring& text,
    std::vector<ButtonLayout>& buttons) noexcept {
    if (text.empty()) {
        return;
    }
    ButtonLayout layout;
    layout.result = result;
    layout.fallback = text;
    auto run = graphics::TextRun::Create(text, button_style_);
    if (run.ok()) {
        layout.run = std::move(run.value());
    }
    buttons.push_back(std::move(layout));
}

Size ContentDialog::ArrangeOverride(Size final_size) noexcept {
    const float width = CardWidth(final_size);
    const float height = std::min(CardHeight(width), final_size.height - 24.0f);
    card_local_ = Rect{
        (final_size.width - width) / 2.0f,
        (final_size.height - height) / 2.0f,
        width,
        height};

    buttons_.clear();
    AddButton(ContentDialogResult::Close, close_text_, buttons_);
    AddButton(ContentDialogResult::Secondary, secondary_text_, buttons_);
    AddButton(ContentDialogResult::Primary, primary_text_, buttons_);

    const float button_top = card_local_.y + height - kCardPadding - kButtonHeight;
    float x = card_local_.x + width - kCardPadding;
    for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
        const float text_width = it->run != nullptr
            ? it->run->Measure().width
            : static_cast<float>(it->fallback.size()) * 7.0f;
        const float button_width = std::max(kButtonMinWidth, text_width + kButtonPadding * 2.0f);
        x -= button_width;
        it->rect = Rect{x, button_top, button_width, kButtonHeight};
        x -= kButtonGap;
    }

    float y = card_local_.y + kCardPadding;
    title_local_y_ = y;
    if (title_run_ != nullptr) {
        y += title_run_->Measure().height + kTitleGap;
    }
    message_local_y_ = y;
    return final_size;
}

int ContentDialog::ButtonAt(Point point) const noexcept {
    const float local_x = point.x - bounds_.x;
    const float local_y = point.y - bounds_.y;
    for (std::size_t index = 0; index < buttons_.size(); ++index) {
        const Rect& rect = buttons_[index].rect;
        if (local_x >= rect.x && local_x < rect.Right() && local_y >= rect.y &&
            local_y < rect.Bottom()) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void ContentDialog::PaintContent(ID2D1RenderTarget* target) noexcept {
    const Theme& colors = Colors();

    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(0x000000, kScrimAlpha), brush.GetAddressOf()))) {
        target->FillRectangle(
            D2D1::RectF(bounds_.x, bounds_.y, bounds_.Right(), bounds_.Bottom()),
            brush.Get());
    }

    const D2D1_RECT_F card = D2D1::RectF(
        bounds_.x + card_local_.x,
        bounds_.y + card_local_.y,
        bounds_.x + card_local_.Right(),
        bounds_.y + card_local_.Bottom());

    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.surface), brush.GetAddressOf()))) {
        target->FillRoundedRectangle(
            D2D1::RoundedRect(card, kCardCorner, kCardCorner), brush.Get());
    }
    if (SUCCEEDED(target->CreateSolidColorBrush(
            D2D1::ColorF(colors.surface_border), brush.GetAddressOf()))) {
        target->DrawRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(card.left + 0.5f, card.top + 0.5f, card.right - 0.5f, card.bottom - 0.5f),
                kCardCorner,
                kCardCorner),
            brush.Get(),
            1.0f);
    }

    if (title_run_ != nullptr) {
        title_run_->Draw(
            target,
            Point{bounds_.x + card_local_.x + kCardPadding, bounds_.y + title_local_y_},
            colors.text);
    }
    if (message_run_ != nullptr) {
        message_run_->Draw(
            target,
            Point{bounds_.x + card_local_.x + kCardPadding, bounds_.y + message_local_y_},
            colors.text_secondary);
    }

    for (std::size_t index = 0; index < buttons_.size(); ++index) {
        const ButtonLayout& button = buttons_[index];
        const bool primary = button.result == ContentDialogResult::Primary;
        const bool hovered = hovered_button_ == static_cast<int>(index);
        std::uint32_t fill = primary ? colors.accent : colors.button;
        if (!primary && hovered) {
            fill = colors.button_hover;
        }
        const D2D1_RECT_F button_rect = D2D1::RectF(
            bounds_.x + button.rect.x,
            bounds_.y + button.rect.y,
            bounds_.x + button.rect.Right(),
            bounds_.y + button.rect.Bottom());
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(fill), brush.GetAddressOf()))) {
            target->FillRoundedRectangle(
                D2D1::RoundedRect(button_rect, corner::kControl, corner::kControl),
                brush.Get());
        }
        if (!primary &&
            SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.button_border), brush.GetAddressOf()))) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        button_rect.left + 0.5f,
                        button_rect.top + 0.5f,
                        button_rect.right - 0.5f,
                        button_rect.bottom - 0.5f),
                    corner::kControl,
                    corner::kControl),
                brush.Get(),
                1.0f);
        }
        if (button.run != nullptr) {
            const Size measured = button.run->Measure();
            const std::uint32_t text_color = primary ? colors.background : colors.text;
            button.run->Draw(
                target,
                Point{
                    bounds_.x + button.rect.x + (button.rect.width - measured.width) / 2.0f,
                    bounds_.y + button.rect.y + (button.rect.height - measured.height) / 2.0f},
                text_color);
        }
    }

    if (IsFocused()) {
        if (SUCCEEDED(target->CreateSolidColorBrush(
                D2D1::ColorF(colors.accent), brush.GetAddressOf()))) {
            target->DrawRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(card.left + 1.5f, card.top + 1.5f, card.right - 1.5f, card.bottom - 1.5f),
                    kCardCorner,
                    kCardCorner),
                brush.Get(),
                1.5f);
        }
    }
}

void ContentDialog::OnPointerMove(Point point) noexcept {
    const int next = ButtonAt(point);
    if (next != hovered_button_) {
        hovered_button_ = next;
        Invalidate();
    }
}

void ContentDialog::OnPointerDown(Point point) noexcept {
    pressed_button_ = ButtonAt(point);
}

void ContentDialog::OnPointerUp(Point point) noexcept {
    const int index = ButtonAt(point);
    const bool activate = pressed_button_ >= 0 && index == pressed_button_;
    pressed_button_ = -1;
    if (activate) {
        Finish(buttons_[static_cast<std::size_t>(index)].result);
    }
}

bool ContentDialog::IsFocusable() const noexcept {
    return IsEnabled();
}

bool ContentDialog::OnKeyDown(unsigned int key) noexcept {
    if (key != VK_RETURN) {
        return false;
    }
    for (const ButtonLayout& button : buttons_) {
        if (button.result == default_result_) {
            Finish(button.result);
            return true;
        }
    }
    return false;
}

void ContentDialog::Finish(ContentDialogResult result) noexcept {
    if (reported_) {
        return;
    }
    reported_ = true;
    result_ = result;
    // Close first, then report: a handler is free to open another popup.
    RequestClosePopup();
    if (result_handler_) {
        auto handler = result_handler_;
        handler(result_);
    }
}

void ContentDialog::Show(Element& host) {
    if (showing_) {
        return;
    }
    showing_ = true;
    reported_ = false;
    result_ = ContentDialogResult::None;
    hovered_button_ = -1;
    pressed_button_ = -1;

    SetPopupClosedHandler([this] {
        showing_ = false;
        if (!reported_) {
            // Dismissed by the layer (Escape or a replaced popup): treat it as
            // the close button, like WinUI does.
            reported_ = true;
            result_ = ContentDialogResult::Close;
            if (result_handler_) {
                auto handler = result_handler_;
                handler(result_);
            }
        }
        Invalidate();
    });

    AddRef();
    Ref<Element> self(this);
    host.RequestPopup(std::move(self), Point{});
}

void ContentDialog::Hide() noexcept {
    if (showing_) {
        RequestClosePopup();
    }
}

AccessibleRole ContentDialog::AccessibilityRole() const noexcept {
    return AccessibleRole::Group;
}

std::wstring ContentDialog::AccessibilityName() const {
    return title_;
}

}  // namespace nopeui
