#include "shell/window_capture.h"

#include <Windows.Graphics.Capture.Interop.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/wrappers/corewrappers.h>

#include <algorithm>
#include <cstring>

#include "core/wallpaper_layout.h"
#include "render/surface.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Gc = ABI::Windows::Graphics::Capture;
namespace DirectX = ABI::Windows::Graphics::DirectX;

namespace seventaskbar {
namespace {

// Au-delà, les fenêtres les plus basses sont ignorées (masquées par les autres).
constexpr std::size_t kMaxWindows = 8;
constexpr DirectX::DirectXPixelFormat kFormat =
    DirectX::DirectXPixelFormat_B8G8R8A8UIntNormalized;

template <typename T>
void CloseObject(const ComPtr<T>& object) noexcept {
    ComPtr<ABI::Windows::Foundation::IClosable> closable;
    if (object && SUCCEEDED(object.As(&closable))) {
        closable->Close();
    }
}

// Bords visibles de la fenêtre : la capture commence là, sans les bordures
// invisibles de redimensionnement.
bool VisibleBounds(HWND window, Rect& bounds) noexcept {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect,
                                     sizeof(rect))) &&
        !GetWindowRect(window, &rect)) {
        return false;
    }
    bounds = {rect.left, rect.top, rect.right, rect.bottom};
    return true;
}

}  // namespace

WindowCapturer::~WindowCapturer() { Stop(); }

bool WindowCapturer::Initialize() noexcept {
    initialized_ = true;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IInspectable> inspectable;
    // Le périphérique de la barre : un second coûterait plus de 40 Mo.
    d3d_ = SharedD3D11Device();
    if (d3d_) {
        d3d_->GetImmediateContext(&immediate_);
    }
    if (!d3d_ || !immediate_ || FAILED(d3d_.As(&dxgi)) ||
        FAILED(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), &inspectable)) ||
        FAILED(inspectable.As(&device_))) {
        d3d_.Reset();
        immediate_.Reset();
        device_.Reset();
        return false;
    }
    available_ = true;
    return true;
}

bool WindowCapturer::Open(HWND window, Capture& capture) noexcept {
    ComPtr<IGraphicsCaptureItemInterop> interop;
    ComPtr<Gc::IDirect3D11CaptureFramePoolStatics2> statics;
    if (FAILED(RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_Graphics_Capture_GraphicsCaptureItem).Get(),
            IID_PPV_ARGS(&interop))) ||
        FAILED(interop->CreateForWindow(window, IID_PPV_ARGS(&capture.item))) ||
        FAILED(capture.item->get_Size(&capture.size)) ||
        FAILED(RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_Graphics_Capture_Direct3D11CaptureFramePool)
                .Get(),
            IID_PPV_ARGS(&statics))) ||
        FAILED(statics->CreateFreeThreaded(device_.Get(), kFormat, 1, capture.size,
                                           &capture.pool)) ||
        FAILED(capture.pool->CreateCaptureSession(capture.item.Get(), &capture.session))) {
        Close(capture);
        return false;
    }
    // Ni curseur, ni bordure jaune autour de la fenêtre capturée.
    ComPtr<Gc::IGraphicsCaptureSession2> session2;
    if (SUCCEEDED(capture.session.As(&session2))) {
        session2->put_IsCursorCaptureEnabled(false);
    }
    ComPtr<Gc::IGraphicsCaptureSession3> session3;
    if (SUCCEEDED(capture.session.As(&session3))) {
        session3->put_IsBorderRequired(false);
    }
    if (FAILED(capture.session->StartCapture())) {
        Close(capture);
        return false;
    }
    return true;
}

void WindowCapturer::Close(Capture& capture) noexcept {
    CloseObject(capture.session);
    CloseObject(capture.pool);
    capture.session.Reset();
    capture.pool.Reset();
    capture.item.Reset();
    capture.texture.Reset();
}

void WindowCapturer::Stop() noexcept {
    for (auto& [window, capture] : captures_) {
        Close(capture);
    }
    captures_.clear();
    order_.clear();
    // Relâché sans fenêtre sous la barre ; repris à la prochaine.
    device_.Reset();
    immediate_.Reset();
    d3d_.Reset();
    initialized_ = false;
}

bool WindowCapturer::Grab(HWND window, Capture& capture, const Rect& area) noexcept {
    bool changed = false;
    // Dernière image arrivée : copiée, car le tampon de la capture est réutilisé.
    ComPtr<Gc::IDirect3D11CaptureFrame> frame;
    for (ComPtr<Gc::IDirect3D11CaptureFrame> next;
         SUCCEEDED(capture.pool->TryGetNextFrame(&next)) && next;) {
        if (frame) {
            CloseObject(frame);
        }
        frame = std::move(next);
    }
    if (frame) {
        ABI::Windows::Graphics::SizeInt32 content{};
        ComPtr<DirectX::Direct3D11::IDirect3DSurface> surface;
        ComPtr<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
        ComPtr<ID3D11Texture2D> source;
        if (SUCCEEDED(frame->get_ContentSize(&content)) &&
            SUCCEEDED(frame->get_Surface(&surface)) && SUCCEEDED(surface.As(&access)) &&
            SUCCEEDED(access->GetInterface(IID_PPV_ARGS(&source)))) {
            D3D11_TEXTURE2D_DESC description{};
            source->GetDesc(&description);
            if (!capture.texture || capture.textureWidth != description.Width ||
                capture.textureHeight != description.Height) {
                capture.texture.Reset();
                description.Usage = D3D11_USAGE_DEFAULT;
                description.BindFlags = 0;
                description.CPUAccessFlags = 0;
                description.MiscFlags = 0;
                if (SUCCEEDED(d3d_->CreateTexture2D(&description, nullptr, &capture.texture))) {
                    capture.textureWidth = description.Width;
                    capture.textureHeight = description.Height;
                }
            }
            if (capture.texture) {
                immediate_->CopyResource(capture.texture.Get(), source.Get());
                capture.content = content;
                changed = true;
            }
        }
        CloseObject(frame);
        // La fenêtre a changé de taille : tampons à la nouvelle taille.
        if (content.Width > 0 && content.Height > 0 &&
            (content.Width != capture.size.Width || content.Height != capture.size.Height)) {
            capture.size = content;
            capture.pool->Recreate(device_.Get(), kFormat, 1, content);
        }
    }

    // La partie de la fenêtre sur la zone ; recopiée si l'image ou la position
    // a changé (déplacer une fenêtre ne produit pas de nouvelle image).
    Rect bounds;
    if (!capture.texture || !VisibleBounds(window, bounds)) {
        return changed;
    }
    const Rect shown{bounds.left, bounds.top,
                     bounds.left + std::min<int>(capture.content.Width,
                                                 static_cast<int>(capture.textureWidth)),
                     bounds.top + std::min<int>(capture.content.Height,
                                                static_cast<int>(capture.textureHeight))};
    const Rect region = Intersect(shown, area);
    if (!changed && region == capture.region && region == capture.copied) {
        return false;
    }
    capture.region = region;
    capture.copied = region;
    const int width = region.right - region.left;
    const int height = region.bottom - region.top;
    if (width <= 0 || height <= 0) {
        capture.pixels.clear();
        return true;
    }
    D3D11_TEXTURE2D_DESC staging{};
    staging.Width = static_cast<UINT>(width);
    staging.Height = static_cast<UINT>(height);
    staging.MipLevels = 1;
    staging.ArraySize = 1;
    staging.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    staging.SampleDesc.Count = 1;
    staging.Usage = D3D11_USAGE_STAGING;
    staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readable;
    if (FAILED(d3d_->CreateTexture2D(&staging, nullptr, &readable))) {
        return changed;
    }
    const D3D11_BOX box{static_cast<UINT>(region.left - bounds.left),
                        static_cast<UINT>(region.top - bounds.top), 0,
                        static_cast<UINT>(region.right - bounds.left),
                        static_cast<UINT>(region.bottom - bounds.top), 1};
    immediate_->CopySubresourceRegion(readable.Get(), 0, 0, 0, 0, capture.texture.Get(), 0,
                                      &box);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(immediate_->Map(readable.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return changed;
    }
    try {
        const std::size_t row = static_cast<std::size_t>(width) * 4;
        capture.pixels.resize(row * static_cast<std::size_t>(height));
        for (int y = 0; y < height; ++y) {
            std::memcpy(capture.pixels.data() + row * static_cast<std::size_t>(y),
                        static_cast<const std::uint8_t*>(mapped.pData) +
                            static_cast<std::size_t>(mapped.RowPitch) * y,
                        row);
        }
    } catch (...) {
        capture.pixels.clear();
    }
    immediate_->Unmap(readable.Get(), 0);
    return true;
}

bool WindowCapturer::Update(const std::vector<HWND>& windows, const Rect& area) noexcept {
    if (!initialized_) {
        Initialize();
    }
    if (!available_) {
        return false;
    }
    bool changed = false;
    std::vector<HWND> wanted;
    try {
        wanted.assign(windows.begin(),
                      windows.begin() + static_cast<std::ptrdiff_t>(
                                            std::min(windows.size(), kMaxWindows)));
        // Fenêtres qui ne passent plus dessous : sessions fermées.
        for (auto it = captures_.begin(); it != captures_.end();) {
            if (std::find(wanted.begin(), wanted.end(), it->first) == wanted.end()) {
                Close(it->second);
                it = captures_.erase(it);
                changed = true;
            } else {
                ++it;
            }
        }
        for (const HWND window : wanted) {
            auto found = captures_.find(window);
            if (found == captures_.end()) {
                Capture capture;
                if (!Open(window, capture)) {
                    continue;  // capture refusée : la fenêtre n'apparaîtra pas
                }
                found = captures_.emplace(window, std::move(capture)).first;
                changed = true;
            }
            changed = Grab(window, found->second, area) || changed;
        }
        changed = changed || wanted != order_;
        order_ = std::move(wanted);
    } catch (...) {
        return false;
    }
    return changed;
}

void WindowCapturer::Compose(WallpaperStrip& strip) const {
    const int stride = strip.width() * 4;
    // De la plus basse à la plus haute : les plus hautes recouvrent les autres.
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        const auto found = captures_.find(*it);
        if (found == captures_.end()) {
            continue;
        }
        const Capture& capture = found->second;
        const Rect part = Intersect(capture.region, strip.area);
        const int width = capture.region.right - capture.region.left;
        if (part.right <= part.left || capture.pixels.size() <
                                           static_cast<std::size_t>(width) * 4 *
                                               static_cast<std::size_t>(capture.region.bottom -
                                                                        capture.region.top)) {
            continue;
        }
        for (int y = part.top; y < part.bottom; ++y) {
            const std::uint8_t* source =
                capture.pixels.data() +
                (static_cast<std::size_t>(y - capture.region.top) * width +
                 static_cast<std::size_t>(part.left - capture.region.left)) * 4;
            std::uint8_t* target = strip.pixels.data() +
                                   static_cast<std::size_t>(y - strip.area.top) * stride +
                                   static_cast<std::size_t>(part.left - strip.area.left) * 4;
            for (int x = part.left; x < part.right; ++x, source += 4, target += 4) {
                // Alpha prémultiplié (coins arrondis transparents).
                const unsigned alpha = source[3];
                for (int c = 0; c < 3; ++c) {
                    target[c] = static_cast<std::uint8_t>(
                        source[c] + (target[c] * (255u - alpha) + 127u) / 255u);
                }
            }
        }
    }
}

}  // namespace seventaskbar
