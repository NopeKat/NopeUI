#ifndef NOPEUI_CONTROLS_INFO_BAR_H_
#define NOPEUI_CONTROLS_INFO_BAR_H_

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "nopeui/base/ref.h"
#include "nopeui/layout/element.h"

namespace nopeui {
namespace graphics {
class TextRun;
}

enum class InfoBarSeverity {
    Informational = 0,
    Success = 1,
    Warning = 2,
    Error = 3,
};

// One-line banner for a state the page wants to point at: a tinted row with a
// severity mark, a title, an optional message and a close button.
class InfoBar : public Element {
public:
    static Ref<InfoBar> Create() noexcept;

    void SetSeverity(InfoBarSeverity severity) noexcept;
    InfoBarSeverity Severity() const noexcept {
        return severity_;
    }

    void SetTitle(std::wstring text) noexcept;
    void SetMessage(std::wstring text) noexcept;

    void SetIsOpen(bool open) noexcept;
    bool IsOpen() const noexcept {
        return open_;
    }

    void SetIsClosable(bool closable) noexcept;
    bool IsClosable() const noexcept {
        return closable_;
    }

    void SetOnClose(std::function<void()> handler) noexcept {
        close_handler_ = std::move(handler);
    }

    std::wstring_view TypeName() const noexcept override {
        return L"InfoBar";
    }

protected:
    Size MeasureOverride(Size available) noexcept override;
    void PaintContent(ID2D1RenderTarget* target) noexcept override;
    void OnPointerEnter() noexcept override;
    void OnPointerLeave() noexcept override;
    void OnPointerMove(Point point) noexcept override;
    void OnPointerDown(Point point) noexcept override;
    void OnPointerUp(Point point) noexcept override;
    AccessibleRole AccessibilityRole() const noexcept override;
    std::wstring AccessibilityName() const override;

private:
    InfoBar() noexcept = default;

    struct Texts {
        std::unique_ptr<graphics::TextRun> title;
        std::unique_ptr<graphics::TextRun> message;
    };

    void RebuildRuns() noexcept;
    Rect CloseRect() const noexcept;
    bool CloseHit(Point point) const noexcept;

    Texts texts_;
    std::wstring title_;
    std::wstring message_;
    std::function<void()> close_handler_;
    InfoBarSeverity severity_ = InfoBarSeverity::Informational;
    bool open_ = true;
    bool closable_ = true;
    bool hovered_ = false;
    bool close_hovered_ = false;
    bool pressed_ = false;
};

}  // namespace nopeui

#endif  // NOPEUI_CONTROLS_INFO_BAR_H_
