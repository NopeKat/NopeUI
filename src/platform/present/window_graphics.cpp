#include "window_graphics.h"

namespace nopeui {

// Device set up and the resize path.

// Resize
Result<void> WindowGraphics::Resize(int width, int height, bool exact) noexcept {
        if (width <= 0 || height <= 0) {
            return Result<void>::Ok();
        }
        pixel_width_ = width;
        pixel_height_ = height;

        if (flip_model_) {
            auto resized = CreateFlipSwapChain(width, height);
            if (!resized.ok()) {
                return resized;
            }
            content_width_ = DipExtent(width);
            content_height_ = DipExtent(height);
            surface_width_ = width;
            surface_height_ = height;
            return Result<void>::Ok();
        }

        const int target_width =
            exact ? width : (surface_width_ >= width ? surface_width_ : AllocationExtent(width));
        const int target_height =
            exact ? height : (surface_height_ >= height ? surface_height_ : AllocationExtent(height));

        const int async_surfaces = SurfaceCountFor(width, height);
        const int needed_surfaces = async_commit_ ? async_surfaces : 1;
        if (async_commit_) {
            async_surface_count_ = async_surfaces;
        }
        bool all_target =
            surface_count_ >= needed_surfaces && surface_count_ <= needed_surfaces;
        for (int index = 0; index < needed_surfaces; ++index) {
            const auto& state = surfaces_[index];
            if (state.surface == nullptr || state.width != target_width ||
                state.height != target_height) {
                all_target = false;
                break;
            }
        }
        if (all_target) {
            content_width_ = DipExtent(width);
            content_height_ = DipExtent(height);
            full_redraw_required_ = true;
            return Result<void>::Ok();
        }

        if (async_commit_) {
            PrepareForResize();
        }
        for (int index = 0; index < needed_surfaces; ++index) {
            auto& state = surfaces_[index];
            if (state.surface == nullptr) {
                HRESULT result = dcomp_device_->CreateVirtualSurface(
                    static_cast<UINT>(target_width),
                    static_cast<UINT>(target_height),
                    DXGI_FORMAT_B8G8R8A8_UNORM,
                    DXGI_ALPHA_MODE_PREMULTIPLIED,
                    state.surface.GetAddressOf());
                if (FAILED(result)) {
                    return Result<void>::Fail(
                        Error{ErrorCode::PlatformFailure, PlatformError("CreateVirtualSurface", result)});
                }

                if (index == 0) {
                    result = visual_->SetContent(state.surface.Get());
                    if (FAILED(result)) {
                        return Result<void>::Fail(
                            Error{ErrorCode::PlatformFailure, PlatformError("SetContent", result)});
                    }
                }
            } else {
                HRESULT result =
                    state.surface->Resize(static_cast<UINT>(target_width), static_cast<UINT>(target_height));
                if (FAILED(result)) {
                    return Result<void>::Fail(
                        Error{ErrorCode::PlatformFailure, PlatformError("Resize", result)});
                }
            }

            state.width = target_width;
            state.height = target_height;
            state.target_bitmap.Reset();
        }
        const int stale_from = std::min(needed_surfaces, kMaxAsyncSurfaces);
        const int stale_end = std::min(surface_count_, kMaxAsyncSurfaces);
        for (int index = stale_from; index < stale_end; ++index) {
            auto& state = surfaces_[index];
            state.surface.Reset();
            state.target_bitmap.Reset();
            state.width = 0;
            state.height = 0;
        }
        surface_count_ = needed_surfaces;
        if (draw_index_ >= surface_count_) {
            draw_index_ = 0;
        }
        target_bound_index_ = -1;
        full_redraw_required_ = true;
        surface_width_ = target_width;
        surface_height_ = target_height;
        content_width_ = DipExtent(width);
        content_height_ = DipExtent(height);
        return Result<void>::Ok();
}

// Initialize
Result<void> WindowGraphics::Initialize(HWND hwnd, int width, int height) {
        hwnd_ = hwnd;
        UpdateCommitInterval();
        D3D_FEATURE_LEVEL feature_levels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
        };

        HRESULT result = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            feature_levels,
            ARRAYSIZE(feature_levels),
            D3D11_SDK_VERSION,
            d3d_device_.GetAddressOf(),
            nullptr,
            nullptr);
        if (FAILED(result)) {
            result = D3D11CreateDevice(
                nullptr,
                D3D_DRIVER_TYPE_WARP,
                nullptr,
                D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                feature_levels,
                ARRAYSIZE(feature_levels),
                D3D11_SDK_VERSION,
                d3d_device_.GetAddressOf(),
                nullptr,
                nullptr);
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("D3D11CreateDevice", result)});
            }
        }

        result = d3d_device_.As(&dxgi_device_);
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("QueryInterface IDXGIDevice", result)});
        }
        LogAdapterOnce(dxgi_device_.Get());

        result = DCompositionCreateDevice(
            dxgi_device_.Get(),
            IID_PPV_ARGS(dcomp_device_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("DCompositionCreateDevice", result)});
        }

        result = dcomp_device_->CreateTargetForHwnd(hwnd, TRUE, target_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTargetForHwnd", result)});
        }

        result = dcomp_device_->CreateVisual(visual_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateVisual", result)});
        }

        result = target_->SetRoot(visual_.Get());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("SetRoot", result)});
        }

        D2D1_FACTORY_OPTIONS factory_options{};
        result = D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory1),
            &factory_options,
            reinterpret_cast<void**>(d2d_factory_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("D2D1CreateFactory", result)});
        }

        result = d2d_factory_->CreateDevice(dxgi_device_.Get(), d2d_device_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateDevice", result)});
        }

        result = d2d_device_->CreateDeviceContext(
            D2D1_DEVICE_CONTEXT_OPTIONS_NONE, d2d_context_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateDeviceContext", result)});
        }
        d2d_context_->SetDpi(dpi_, dpi_);

        result = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwrite_factory_.GetAddressOf()));
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("DWriteCreateFactory", result)});
        }

        result = dwrite_factory_->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            26.0f,
            L"en-US",
            text_format_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTextFormat", result)});
        }

        result = dwrite_factory_->CreateTextLayout(
            L"NopeUI",
            6,
            text_format_.Get(),
            800.0f,
            60.0f,
            text_layout_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateTextLayout", result)});
        }

        result = d2d_context_->CreateSolidColorBrush(
            D2D1::ColorF(0x1B1B1B), text_brush_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateSolidColorBrush", result)});
        }

        ComPtr<ID2D1BitmapRenderTarget> text_target;
        if (SUCCEEDED(d2d_context_->CreateCompatibleRenderTarget(
                D2D1::SizeF(360.0f, 64.0f), text_target.GetAddressOf()))) {
            ComPtr<ID2D1SolidColorBrush> cache_brush;
            if (SUCCEEDED(text_target->CreateSolidColorBrush(
                    D2D1::ColorF(0x1B1B1B), cache_brush.GetAddressOf()))) {
                text_target->BeginDraw();
                text_target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
                text_target->DrawTextLayout(
                    D2D1::Point2F(0.0f, 0.0f),
                    text_layout_.Get(),
                    cache_brush.Get());
                if (SUCCEEDED(text_target->EndDraw())) {
                    text_target->GetBitmap(text_bitmap_.GetAddressOf());
                }
            }
        }

        result = d2d_context_->CreateSolidColorBrush(
            D2D1::ColorF(0x0067C0), accent_brush_.GetAddressOf());
        if (FAILED(result)) {
            return Result<void>::Fail(
                Error{ErrorCode::PlatformFailure, PlatformError("CreateSolidColorBrush", result)});
        }

        software_render_ = GetSystemMetrics(SM_REMOTESESSION) != 0;

        auto painter_result = graphics::ScenePainter::Create(
            d2d_context_.Get(),
            palette_);
        if (!painter_result.ok()) {
            return Result<void>::Fail(painter_result.error());
        }
        scene_painter_ = std::move(painter_result.value());

        auto surface_result = Resize(width, height);
        if (!surface_result.ok()) {
            return surface_result;
        }

        Render(nullptr, true);
        SetAsyncCommit(true);
        return Result<void>::Ok();
}


}  // namespace nopeui
