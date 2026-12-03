#include "platform_text.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <new>
#include <string_view>

#include "nopeui/base/error.h"
#include "nopeui/base/result.h"
#include "nopeui/graphics/text.h"

namespace nopeui::abi {
namespace {

using graphics::TextRun;
using graphics::TextShaper;
using graphics::TextStyle;

bool HasRunCalls(const nopeui_platform_text& text) noexcept {
    return text.size >=
           offsetof(nopeui_platform_text, fallback) + sizeof(text.fallback);
}

// draw sits after every field the older headers knew, so its presence is a
// question about size, not about the pointer being null.
bool HasDrawCall(const nopeui_platform_text& text) noexcept {
    return text.size >= offsetof(nopeui_platform_text, draw) + sizeof(text.draw);
}

using DrawFn = nopeui_result (*)(void*, nopeui_text_run, void*, double, double,
                                 uint32_t);

// A run the package owns. It keeps copies of the release and draw entries so a
// later platform switch cannot leave it pointing at another backend.
class PlatformTextRun final : public TextRun {
public:
    PlatformTextRun(nopeui_text_run run, void* backend,
                    void (*release)(void*, nopeui_text_run), DrawFn draw,
                    Size size, std::size_t length) noexcept
        : run_(run),
          backend_(backend),
          release_(release),
          draw_(draw),
          size_(size),
          length_(length) {}

    ~PlatformTextRun() override {
        if (release_ != nullptr && run_ != nullptr) {
            release_(backend_, run_);
        }
    }

    Size Measure() const noexcept override {
        return size_;
    }

    // The package reports one advance for the whole line, so caret positions
    // spread the run's width evenly across its code units.
    float CaretX(std::size_t index) const noexcept override {
        if (length_ == 0 || size_.width <= 0.0f) {
            return 0.0f;
        }
        const std::size_t clamped = std::min(index, length_);
        return size_.width * static_cast<float>(clamped) /
               static_cast<float>(length_);
    }

    std::size_t IndexFromX(float x) const noexcept override {
        if (length_ == 0 || size_.width <= 0.0f) {
            return 0;
        }
        const float clamped = std::clamp(x, 0.0f, size_.width);
        const auto index = static_cast<std::size_t>(std::lround(
            clamped / size_.width * static_cast<float>(length_)));
        return std::min(index, length_);
    }

    void Draw(ID2D1RenderTarget* target, Point origin,
              std::uint32_t color) const noexcept override {
        if (draw_ == nullptr) {
            return;
        }
        draw_(backend_, run_, target, static_cast<double>(origin.x),
              static_cast<double>(origin.y), color);
    }

private:
    nopeui_text_run run_ = nullptr;
    void* backend_ = nullptr;
    void (*release_)(void*, nopeui_text_run) = nullptr;
    DrawFn draw_ = nullptr;
    Size size_{};
    std::size_t length_ = 0;
};

// The shaper the engine sees. Binding and unbinding is a pointer assignment,
// so a package can be swapped between tests without allocating.
class PlatformTextShaper final : public TextShaper {
public:
    void Bind(const nopeui_platform_text& text, void* backend) noexcept {
        measure_ = text.measure;
        shape_ = text.shape;
        release_ = text.release_run;
        draw_ = HasDrawCall(text) ? text.draw : nullptr;
        backend_ = backend;
        supported_ = HasRunCalls(text) && shape_ != nullptr;
    }

    void Unbind() noexcept {
        supported_ = false;
        measure_ = nullptr;
        shape_ = nullptr;
        release_ = nullptr;
        draw_ = nullptr;
        backend_ = nullptr;
    }

    Result<std::unique_ptr<TextRun>> Create(std::wstring_view text,
                                            const TextStyle& style,
                                            float max_width) noexcept override {
        if (!supported_ || text.empty()) {
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::Unsupported,
                      "the platform cannot shape this text"});
        }
        nopeui_font_desc font = NOPEUI_FONT_DESC_INIT;
        font.family.data =
            reinterpret_cast<const nopeui_char16*>(style.font_family.data());
        font.family.size = style.font_family.size();
        font.size_dip = static_cast<double>(style.size);
        font.weight = style.bold ? 700 : 400;
        nopeui_str content{reinterpret_cast<const nopeui_char16*>(text.data()),
                           text.size()};
        nopeui_text_run run = nullptr;
        const nopeui_result shaped = shape_(backend_, &font, content, &run);
        if (shaped != NOPEUI_OK || run == nullptr) {
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::PlatformFailure,
                      "the platform could not shape the text"});
        }
        nopeui_text_metrics metrics = NOPEUI_TEXT_METRICS_INIT;
        if (measure_ != nullptr) {
            static_cast<void>(measure_(backend_, &font, content,
                                       static_cast<double>(max_width), &metrics));
        }
        const float fallback_width =
            static_cast<float>(text.size()) * style.size * 0.5f;
        const float width = metrics.width > 0.0 ? static_cast<float>(metrics.width)
                                                : fallback_width;
        const float height = metrics.height > 0.0
                                 ? static_cast<float>(metrics.height)
                                 : style.size * 1.35f;
        auto* created = new (std::nothrow)
            PlatformTextRun(run, backend_, release_, draw_, Size{width, height},
                            text.size());
        if (created == nullptr) {
            if (release_ != nullptr) {
                release_(backend_, run);
            }
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::OutOfMemory, "cannot allocate the platform run"});
        }
        return Result<std::unique_ptr<TextRun>>::Ok(
            std::unique_ptr<TextRun>(created));
    }

private:
    nopeui_result (*measure_)(void*, const nopeui_font_desc*, nopeui_str,
                              double, nopeui_text_metrics*) = nullptr;
    nopeui_result (*shape_)(void*, const nopeui_font_desc*, nopeui_str,
                            nopeui_text_run*) = nullptr;
    void (*release_)(void*, nopeui_text_run) = nullptr;
    DrawFn draw_ = nullptr;
    void* backend_ = nullptr;
    bool supported_ = false;
};

PlatformTextShaper g_platform_shaper;

}  // namespace

void UsePlatformText(const nopeui_platform* platform) noexcept {
    if (platform == nullptr || platform->text == nullptr ||
        !HasRunCalls(*platform->text)) {
        ClearPlatformText();
        return;
    }
    g_platform_shaper.Bind(*platform->text, platform->backend);
    graphics::SetTextShaper(&g_platform_shaper);
}

void ClearPlatformText() noexcept {
    graphics::SetTextShaper(nullptr);
    g_platform_shaper.Unbind();
}

}  // namespace nopeui::abi
