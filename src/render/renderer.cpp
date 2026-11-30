#include "render/renderer.h"

#include <unordered_set>
#include <utility>

#include "render/bar_background.h"
#include "render/metrics.h"

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
void Renderer::Discard() noexcept {
    iconCache_.clear();
    targetBitmap_.Reset();
    context_.Reset();
    d2dDevice_.Reset();
    visual_.Reset();
    compositionTarget_.Reset();
    composition_.Reset();
    swapChain_.Reset();
    d3d_.Reset();
    width_ = 0;
    height_ = 0;
}

bool Renderer::CreateDevice(HWND window, int width, int height) noexcept {
    const auto createD3d = [this](D3D_DRIVER_TYPE type) {
        return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    };
    if (FAILED(createD3d(D3D_DRIVER_TYPE_HARDWARE)) &&
        FAILED(createD3d(D3D_DRIVER_TYPE_WARP))) {
        return false;
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(d3d_.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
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
    if (FAILED(factory->CreateSwapChainForComposition(d3d_.Get(), &description, nullptr,
                                                      &swapChain_))) {
        return false;
    }

    if (FAILED(D2D1CreateDevice(dxgiDevice.Get(), nullptr, &d2dDevice_)) ||
        FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                               &context_))) {
        return false;
    }

    if (FAILED(DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&composition_))) ||
        FAILED(composition_->CreateTargetForHwnd(window, TRUE, &compositionTarget_)) ||
        FAILED(composition_->CreateVisual(&visual_)) ||
        FAILED(visual_->SetContent(swapChain_.Get())) ||
        FAILED(compositionTarget_->SetRoot(visual_.Get())) ||
        FAILED(composition_->Commit())) {
        return false;
    }

    width_ = width;
    height_ = height;
    return CreateTargetBitmap();
}

bool Renderer::CreateTargetBitmap() noexcept {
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

bool Renderer::Resize(int width, int height) noexcept {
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

bool Renderer::Draw(HWND window, int width, int height, const BarVisual& visual) {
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
            // Le contexte reste à 96 DPI : on dessine en pixels physiques et les
            // épaisseurs sont mises à l'échelle ici.
            const float line = LineWidth(visual.dpi);
            const float barHeight = static_cast<float>(height);
            PaintBarBackground(context_.Get(), static_cast<float>(width), barHeight, line,
                               visual.colorization);
            if (visual.startZoneWidth > 0) {
                DrawOrb(context_.Get(),
                        D2D1::Point2F(static_cast<float>(visual.startZoneWidth) * 0.5f,
                                      barHeight * 0.5f),
                        barHeight * kOrbRadiusRatio, visual.orb);
            }
            PaintButtons(visual, line);
            if (SUCCEEDED(context_->EndDraw()) && SUCCEEDED(swapChain_->Present(1, 0))) {
                return true;
            }
        }
        Discard();
    }
    return false;
}

ID2D1Bitmap1* Renderer::IconBitmap(const IconImage& icon) {
    const auto cached = iconCache_.find(icon.id);
    if (cached != iconCache_.end()) {
        return cached->second.Get();
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(context_->CreateBitmap(D2D1::SizeU(icon.width, icon.height),
                                      icon.pixels.data(), icon.width * 4, properties,
                                      &bitmap))) {
        return nullptr;
    }
    return iconCache_.emplace(icon.id, std::move(bitmap)).first->second.Get();
}

void Renderer::PaintButtons(const BarVisual& visual, float line) {
    std::unordered_set<std::uint64_t> used;
    for (const ButtonVisual& button : visual.buttons) {
        ID2D1Bitmap1* bitmap = nullptr;
        if (button.icon) {
            bitmap = IconBitmap(*button.icon);
            used.insert(button.icon->id);
        }
        DrawTaskButton(context_.Get(), button, bitmap, visual.iconSize, line);
    }
    // Libère les icônes des boutons disparus.
    std::erase_if(iconCache_,
                  [&used](const auto& entry) { return !used.contains(entry.first); });
}

}  // namespace seventaskbar
