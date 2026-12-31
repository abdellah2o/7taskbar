#include "render/surface.h"

#include <d3d11_4.h>

#include "render/gradients.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

struct GraphicsDevice {
    ComPtr<ID3D11Device> d3d;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIFactory2> factory;
    ComPtr<ID2D1Device> d2d;
    ComPtr<IDCompositionDevice> composition;
    bool lost = false;
};

namespace {

// Le périphérique en cours, créé au besoin et libéré avec la dernière surface.
std::shared_ptr<GraphicsDevice> AcquireDevice() noexcept {
    static std::weak_ptr<GraphicsDevice> current;
    if (std::shared_ptr<GraphicsDevice> device = current.lock();
        device && !device->lost) {
        return device;
    }
    std::shared_ptr<GraphicsDevice> device;
    try {
        device = std::make_shared<GraphicsDevice>();
    } catch (...) {
        return nullptr;
    }
    const auto createD3d = [&device](D3D_DRIVER_TYPE type) {
        return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, &device->d3d, nullptr,
                                 nullptr);
    };
    if (FAILED(createD3d(D3D_DRIVER_TYPE_HARDWARE)) &&
        FAILED(createD3d(D3D_DRIVER_TYPE_WARP))) {
        return nullptr;
    }
    ComPtr<IDXGIAdapter> adapter;
    if (FAILED(device->d3d.As(&device->dxgi)) ||
        FAILED(device->dxgi->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&device->factory))) ||
        FAILED(D2D1CreateDevice(device->dxgi.Get(), nullptr, &device->d2d)) ||
        FAILED(DCompositionCreateDevice(device->dxgi.Get(),
                                        IID_PPV_ARGS(&device->composition)))) {
        return nullptr;
    }
    // La capture des fenêtres peut s'en servir depuis ses propres fils.
    ComPtr<ID3D11Multithread> multithread;
    if (SUCCEEDED(device->d3d.As(&multithread))) {
        multithread->SetMultithreadProtected(TRUE);
    }
    current = device;
    return device;
}

}  // namespace

SharedGraphics AcquireSharedGraphics() noexcept {
    SharedGraphics shared;
    if (const std::shared_ptr<GraphicsDevice> device = AcquireDevice()) {
        ComPtr<ID2D1Factory> factory;
        device->d2d->GetFactory(&factory);
        if (factory && SUCCEEDED(factory.As(&shared.lock))) {
            shared.device = device->d3d;
        }
    }
    return shared;
}

void CompositionSurface::Discard() noexcept {
    targetBitmap_.Reset();
    context_.Reset();
    // La fenêtre doit être détachée avant de pouvoir recevoir une autre cible.
    if (compositionTarget_) {
        compositionTarget_->SetRoot(nullptr);
    }
    visual_.Reset();
    effect_.Reset();
    compositionTarget_.Reset();
    if (device_ && device_->composition) {
        device_->composition->Commit();
    }
    swapChain_.Reset();
    device_.reset();
    width_ = 0;
    height_ = 0;
}

bool CompositionSurface::CreateDevice(HWND window, int width, int height) noexcept {
    device_ = AcquireDevice();
    if (!device_) {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 description{};
    description.Width = static_cast<UINT>(width);
    description.Height = static_cast<UINT>(height);
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = 2;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    description.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    if (FAILED(device_->factory->CreateSwapChainForComposition(
            device_->d3d.Get(), &description, nullptr, &swapChain_)) ||
        FAILED(device_->d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                                 &context_))) {
        return false;
    }

    IDCompositionDevice* composition = device_->composition.Get();
    if (FAILED(composition->CreateTargetForHwnd(window, TRUE, &compositionTarget_)) ||
        FAILED(composition->CreateVisual(&visual_)) ||
        FAILED(visual_->SetContent(swapChain_.Get())) ||
        FAILED(compositionTarget_->SetRoot(visual_.Get())) ||
        FAILED(composition->Commit())) {
        return false;
    }

    if (opacity_ < 1.0f) {
        SetOpacity(opacity_);
    }
    ++generation_;
    width_ = width;
    height_ = height;
    return CreateTargetBitmap();
}

void CompositionSurface::SetOpacity(float opacity) noexcept {
    opacity_ = opacity;
    if (!visual_ || !device_) {
        return;  // appliquée à la création
    }
    IDCompositionDevice* composition = device_->composition.Get();
    if (!effect_ && (FAILED(composition->CreateEffectGroup(&effect_)) ||
                     FAILED(visual_->SetEffect(effect_.Get())))) {
        effect_.Reset();
        return;
    }
    effect_->SetOpacity(opacity);
    composition->Commit();
}

bool CompositionSurface::CreateTargetBitmap() noexcept {
    ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) {
        return false;
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(context_->CreateBitmapFromDxgiSurface(surface.Get(), &properties,
                                                     &targetBitmap_))) {
        return false;
    }
    context_->SetTarget(targetBitmap_.Get());
    return true;
}

bool CompositionSurface::Resize(int width, int height) noexcept {
    context_->SetTarget(nullptr);
    targetBitmap_.Reset();
    if (FAILED(swapChain_->ResizeBuffers(0, static_cast<UINT>(width),
                                         static_cast<UINT>(height),
                                         DXGI_FORMAT_UNKNOWN, 0))) {
        return false;
    }
    width_ = width;
    height_ = height;
    return CreateTargetBitmap();
}

bool CompositionSurface::Draw(HWND window, int width, int height,
                              const std::function<void(ID2D1DeviceContext*)>& paint) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    // Deux essais : le second repart d'un périphérique neuf.
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool ready = true;
        if (!context_) {
            ready = CreateDevice(window, width, height);
        } else if (width != width_ || height != height_) {
            ready = Resize(width, height);
        }
        if (ready) {
            context_->BeginDraw();
            context_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
            paint(context_.Get());
            if (SUCCEEDED(context_->EndDraw()) && SUCCEEDED(swapChain_->Present(1, 0))) {
                return true;
            }
        }
        // Le second essai repart d'un périphérique neuf.
        if (device_) {
            device_->lost = true;
        }
        ClearGradientCache();
        Discard();
    }
    return false;
}

}  // namespace seventaskbar
