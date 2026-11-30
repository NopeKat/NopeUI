#include "window_graphics.h"

namespace nopeui {

// Swap chain and surface lifecycle: creating the flip chain, the software
// surface, and releasing or resizing the buffers.

// CreateFlipSwapChain
Result<void> WindowGraphics::CreateFlipSwapChain(int width, int height) noexcept {
        if (swap_chain_ != nullptr) {
            if (d2d_context_ != nullptr) {
                d2d_context_->SetTarget(nullptr);
            }
            for (auto& state : flip_states_) {
                state.target_bitmap.Reset();
            }
            target_bound_index_ = -1;
            // The chain was created with the waitable-object flag, and
            // ResizeBuffers rejects a flag set that does not match creation.
            HRESULT result = swap_chain_->ResizeBuffers(
                0,
                static_cast<UINT>(width),
                static_cast<UINT>(height),
                DXGI_FORMAT_UNKNOWN,
                DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("ResizeBuffers", result)});
            }
        } else {
            ComPtr<IDXGIAdapter> adapter;
            HRESULT result = dxgi_device_->GetAdapter(adapter.GetAddressOf());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("GetAdapter", result)});
            }
            ComPtr<IDXGIFactory2> factory;
            result = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("GetParent", result)});
            }
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Width = static_cast<UINT>(width);
            desc.Height = static_cast<UINT>(height);
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = kFlipBufferCount;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
            result = factory->CreateSwapChainForComposition(
                d3d_device_.Get(), &desc, nullptr, swap_chain_.GetAddressOf());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("CreateSwapChainForComposition", result)});
            }
            result = visual_->SetContent(swap_chain_.Get());
            if (FAILED(result)) {
                return Result<void>::Fail(
                    Error{ErrorCode::PlatformFailure, PlatformError("SetContent(swap chain)", result)});
            }
            ComPtr<IDXGISwapChain2> swap_chain2;
            if (SUCCEEDED(swap_chain_->QueryInterface(IID_PPV_ARGS(swap_chain2.GetAddressOf())))) {
                if (FAILED(swap_chain2->SetMaximumFrameLatency(kFlipMaxFrameLatency))) {
                    swap_chain2->SetMaximumFrameLatency(1);
                }
                frame_latency_waitable_ = swap_chain2->GetFrameLatencyWaitableObject();
            }
        }
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
            state.width = width;
            state.height = height;
        }
        first_flip_present_ = true;
        full_redraw_required_ = true;
        return Result<void>::Ok();
}

// EnsureSoftwareSurface
bool WindowGraphics::EnsureSoftwareSurface(int width, int height) noexcept {
        if (width <= 0 || height <= 0) {
            return false;
        }
        if (software_surface_ == nullptr ||
            software_surface_->Width() != width ||
            software_surface_->Height() != height) {
            auto created = graphics::OffscreenSurface::Create(width, height, dpi_);
            if (!created.ok()) {
                software_surface_.reset();
                software_painter_.reset();
                software_bitmap_.Reset();
                return false;
            }
            software_surface_ = std::move(created.value());
            software_painter_.reset();
            software_bitmap_.Reset();
        }
        if (software_painter_ == nullptr) {
            auto painter = graphics::ScenePainter::Create(
                software_surface_->Target(),
                palette_);
            if (!painter.ok()) {
                software_surface_.reset();
                software_painter_.reset();
                software_bitmap_.Reset();
                return false;
            }
            software_painter_ = std::move(painter.value());
        }
        return true;
}


// ReleaseSurface
void WindowGraphics::ReleaseSurface() noexcept {
        CancelCommitTimer();
        for (auto& state : flip_states_) {
            state.target_bitmap.Reset();
            state.width = 0;
            state.height = 0;
        }
        if (frame_latency_waitable_ != nullptr) {
            CloseHandle(frame_latency_waitable_);
            frame_latency_waitable_ = nullptr;
        }
        swap_chain_.Reset();
        for (auto& state : surfaces_) {
            state.target_bitmap.Reset();
            state.surface.Reset();
        }
        surface_count_ = 0;
        target_bound_index_ = -1;
        surface_width_ = 0;
        surface_height_ = 0;
        content_width_ = 0;
        content_height_ = 0;
}

// PrepareForResize
void WindowGraphics::PrepareForResize() noexcept {
        DropQueuedCommits();
        std::unique_lock<std::mutex> lock(commit_mutex_);
        commit_cv_.wait(lock, [this] {
            return commit_in_flight_ < 0;
        });
}

// EnsureSurfaceSize
HRESULT WindowGraphics::EnsureSurfaceSize(int index) noexcept {
        auto& state = surfaces_[index];
        if (state.surface == nullptr || (state.width == surface_width_ && state.height == surface_height_)) {
            return S_OK;
        }
        HRESULT result =
            state.surface->Resize(static_cast<UINT>(surface_width_), static_cast<UINT>(surface_height_));
        if (FAILED(result)) {
            return result;
        }
        state.width = surface_width_;
        state.height = surface_height_;
        state.target_bitmap.Reset();
        target_bound_index_ = -1;
        return S_OK;
}

}  // namespace nopeui
