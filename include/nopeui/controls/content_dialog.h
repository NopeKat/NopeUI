#ifndef NOPEUI_CONTROLS_CONTENT_DIALOG_H_
#define NOPEUI_CONTROLS_CONTENT_DIALOG_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "nopeui/base/ref.h"
#include "nopeui/graphics/text.h"
#include "nopeui/layout/element.h"

namespace nopeui {
namespace graphics {
class TextRun;
}

enum class ContentDialogResult {
    None = 0,
    Primary = 1,
    Secondary = 2,
    Close = 3,
};

// Modal card over a dimmed window. The dialog fills the window like a popup, so
// clicks on the scrim do not dismiss it: a decision is expected. Escape reports
// Close, the same as the close button.
class ContentDialog : public Element {
public:
    static Ref<ContentDialog> Create() noexcept;

    void SetTitle(std::wstring text) noexcept;
    void SetMessage(std::wstring text) noexcept;
    // Type for the body copy. It wraps at the card width, so a larger size
    // makes the card taller instead of clipping the last line.
    void SetMessageTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& MessageTextStyle() const noexcept {
        return message_style_;
    }
    // The heading and the footer buttons can follow the page type as well.
    void SetTitleTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& TitleTextStyle() const noexcept {
        return title_style_;
    }
    void SetButtonTextStyle(graphics::TextStyle style) noexcept;
    const graphics::TextStyle& ButtonTextStyle() const noexcept {
        return button_style_;
    }
    // An empty text hides the button.
    void SetPrimaryButtonText(std::wstring text) noexcept;
    void SetSecondaryButtonText(std::wstring text) noexcept;
    void SetCloseButtonText(std::wstring text) noexcept;
    void SetDefaultResult(ContentDialogResult result) noexcept {
        default_result_ = result;
    }

    void SetOnResult(std::function<void(ContentDialogResult)> handler) noexcept {
        result_handler_ = std::move(handler);
    }

    // Opens over the window that hosts `host`. The dialog stays alive until the
    // popup closes, then reports exactly one result.
    void Show(Element& host);
    void Hide() noexcept;

    ContentDialogResult Result() const noexcept {
        return result_;
    }
    bool IsShowing() const noexcept {
        return showing_;
    }

    std::wstring_view TypeName() const noexcept override {
        return L"ContentDialog";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    Size ArrangeOverride(Size final_size) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerMove(Point point) noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    bool OnKeyDown(unsigned int key) noexcept override;
    bool IsFocusable() const noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;

private:
    ContentDialog() noexcept = default;

    struct ButtonLayout {
        ContentDialogResult result = ContentDialogResult::None;
        Rect rect{};
        std::unique_ptr<graphics::TextRun> run;
        std::wstring fallback;
    };

    void RebuildRuns() noexcept;
    void AddButton(
        ContentDialogResult result,
        const std::wstring& text,
        std::vector<ButtonLayout>& buttons) noexcept;
    float CardWidth(Size available) const noexcept;
    float CardHeight(float card_width) const noexcept;
    int ButtonAt(Point point) const noexcept;
    void Finish(ContentDialogResult result) noexcept;

    std::wstring title_;
    std::wstring message_;
    std::wstring primary_text_;
    std::wstring secondary_text_;
    std::wstring close_text_ = L"Close";
    std::unique_ptr<graphics::TextRun> title_run_;
    std::unique_ptr<graphics::TextRun> message_run_;
    graphics::TextStyle message_style_{};
    graphics::TextStyle title_style_{};
    graphics::TextStyle button_style_{};
    std::function<void(ContentDialogResult)> result_handler_;

    std::vector<ButtonLayout> buttons_;
    Rect card_local_{};
    float title_local_y_ = 0.0f;
    float message_local_y_ = 0.0f;
    ContentDialogResult default_result_ = ContentDialogResult::Primary;
    ContentDialogResult result_ = ContentDialogResult::None;
    int hovered_button_ = -1;
    int pressed_button_ = -1;
    bool showing_ = false;
    bool reported_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_CONTENT_DIALOG_H_
