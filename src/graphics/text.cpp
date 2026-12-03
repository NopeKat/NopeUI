#include "nopeui/graphics/text.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>

namespace nopeui::graphics {
namespace {

using Microsoft::WRL::ComPtr;

std::atomic<TextShaper*> g_shaper{nullptr};

std::string HResultMessage(const char* operation, HRESULT result) {
    char buffer[160];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%s failed with HRESULT 0x%08X",
        operation,
        static_cast<unsigned int>(result));
    return std::string(buffer);
}

Result<IDWriteFactory*> TextFactory() {
    static ComPtr<IDWriteFactory> factory;
    if (factory != nullptr) {
        return Result<IDWriteFactory*>::Ok(factory.Get());
    }
    HRESULT result = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(factory.GetAddressOf()));
    if (FAILED(result)) {
        return Result<IDWriteFactory*>::Fail(
            Error{ErrorCode::PlatformFailure, HResultMessage("DWriteCreateFactory", result)});
    }
    return Result<IDWriteFactory*>::Ok(factory.Get());
}

// The built-in run: a DirectWrite layout with its format cached.
class D2DTextRun final : public TextRun {
public:
    ~D2DTextRun() override = default;

    Size Measure() const noexcept override {
        return impl_->size;
    }

    float CaretX(std::size_t index) const noexcept override {
        if (impl_ == nullptr || impl_->layout == nullptr) {
            return 0.0f;
        }
        const UINT32 position = static_cast<UINT32>(
            std::min<std::size_t>(index, impl_->length));
        float x = 0.0f;
        float y = 0.0f;
        DWRITE_HIT_TEST_METRICS metrics{};
        if (FAILED(impl_->layout->HitTestTextPosition(
                position, FALSE, &x, &y, &metrics))) {
            return 0.0f;
        }
        return x;
    }

    std::size_t IndexFromX(float x) const noexcept override {
        if (impl_ == nullptr || impl_->layout == nullptr) {
            return 0;
        }
        BOOL trailing = FALSE;
        BOOL inside = FALSE;
        DWRITE_HIT_TEST_METRICS metrics{};
        if (FAILED(impl_->layout->HitTestPoint(x, 0.0f, &trailing, &inside, &metrics))) {
            return 0;
        }
        std::size_t position = metrics.textPosition;
        if (trailing != FALSE) {
            position += metrics.length;
        }
        return std::min<std::size_t>(position, impl_->length);
    }

    void Draw(
        ID2D1RenderTarget* target,
        Point origin,
        std::uint32_t color) const noexcept override {
        if (target == nullptr || impl_ == nullptr) {
            return;
        }
        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(color), brush.GetAddressOf()))) {
            return;
        }
        target->DrawTextLayout(
            D2D1::Point2F(origin.x, origin.y), impl_->layout.Get(), brush.Get());
    }

    static Result<std::unique_ptr<TextRun>> Create(
        std::wstring_view text,
        const TextStyle& style,
        float max_width) noexcept {
        auto factory_result = TextFactory();
        if (!factory_result.ok()) {
            return Result<std::unique_ptr<TextRun>>::Fail(factory_result.error());
        }

        auto impl = std::make_unique<Impl>();
        impl->factory = factory_result.value();
        impl->length = text.size();

        const std::wstring family = style.font_family.empty() ? L"Segoe UI" : style.font_family;
        HRESULT result = impl->factory->CreateTextFormat(
            family.c_str(),
            nullptr,
            style.bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            style.size,
            L"en-US",
            impl->format.GetAddressOf());
        if (FAILED(result) && family != L"Segoe UI") {
            result = impl->factory->CreateTextFormat(
                L"Segoe UI",
                nullptr,
                style.bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                style.size,
                L"en-US",
                impl->format.GetAddressOf());
        }
        if (FAILED(result)) {
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::PlatformFailure, HResultMessage("CreateTextFormat", result)});
        }

        if (style.line_spacing > 0.0f) {
            const float line_height = style.size * style.line_spacing;
            impl->format->SetLineSpacing(
                DWRITE_LINE_SPACING_METHOD_UNIFORM,
                line_height,
                line_height * 0.8f);
        }

        switch (style.alignment) {
            case TextAlignment::Center:
                impl->format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                break;
            case TextAlignment::Trailing:
                impl->format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                break;
            case TextAlignment::Leading:
                break;
        }

        const float layout_width = max_width > 1.0f ? max_width : 1.0f;
        result = impl->factory->CreateTextLayout(
            text.data(),
            static_cast<UINT32>(text.size()),
            impl->format.Get(),
            layout_width,
            8192.0f,
            impl->layout.GetAddressOf());
        if (FAILED(result)) {
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::PlatformFailure, HResultMessage("CreateTextLayout", result)});
        }

        impl->layout->SetWordWrapping(
            style.wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (style.ellipsis) {
            ComPtr<IDWriteInlineObject> ellipsis;
            if (SUCCEEDED(impl->factory->CreateEllipsisTrimmingSign(
                    impl->format.Get(), ellipsis.GetAddressOf()))) {
                DWRITE_TRIMMING trimming{};
                trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
                impl->layout->SetTrimming(&trimming, ellipsis.Get());
            }
        }

        DWRITE_TEXT_METRICS metrics{};
        result = impl->layout->GetMetrics(&metrics);
        if (FAILED(result)) {
            return Result<std::unique_ptr<TextRun>>::Fail(
                Error{ErrorCode::PlatformFailure, HResultMessage("GetMetrics", result)});
        }
        impl->size.width = metrics.widthIncludingTrailingWhitespace;
        impl->size.height = metrics.height;

        std::unique_ptr<D2DTextRun> run(new D2DTextRun());
        run->impl_ = std::move(impl);
        return Result<std::unique_ptr<TextRun>>::Ok(std::move(run));
    }

private:
    D2DTextRun() noexcept = default;

    struct Impl {
        ComPtr<IDWriteFactory> factory;
        ComPtr<IDWriteTextFormat> format;
        ComPtr<IDWriteTextLayout> layout;
        Size size;
        std::size_t length = 0;
    };

    std::unique_ptr<Impl> impl_;
};

}  // namespace

TextRun::~TextRun() = default;

TextShaper::~TextShaper() = default;

void SetTextShaper(TextShaper* shaper) noexcept {
    g_shaper.store(shaper, std::memory_order_release);
}

TextShaper* CurrentTextShaper() noexcept {
    return g_shaper.load(std::memory_order_acquire);
}

Result<std::unique_ptr<TextRun>> TextRun::Create(
    std::wstring_view text,
    const TextStyle& style,
    float max_width) noexcept {
    if (text.empty()) {
        return Result<std::unique_ptr<TextRun>>::Fail(
            Error{ErrorCode::InvalidArgument, "text is empty"});
    }
    if (style.size <= 0.0f) {
        return Result<std::unique_ptr<TextRun>>::Fail(
            Error{ErrorCode::InvalidArgument, "text size must be positive"});
    }

    if (TextShaper* shaper = CurrentTextShaper(); shaper != nullptr) {
        return shaper->Create(text, style, max_width);
    }
    return D2DTextRun::Create(text, style, max_width);
}

Result<std::unique_ptr<TextRun>> TextRun::CreateBuiltin(
    std::wstring_view text, const TextStyle& style, float max_width) noexcept {
    if (text.empty()) {
        return Result<std::unique_ptr<TextRun>>::Fail(
            Error{ErrorCode::InvalidArgument, "text is empty"});
    }
    if (style.size <= 0.0f) {
        return Result<std::unique_ptr<TextRun>>::Fail(
            Error{ErrorCode::InvalidArgument, "text size must be positive"});
    }
    return D2DTextRun::Create(text, style, max_width);
}

}  // namespace nopeui::graphics
