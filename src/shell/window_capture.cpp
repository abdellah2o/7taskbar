#include "shell/window_capture.h"

#include <Windows.Graphics.Capture.Interop.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi.h>
#include <roapi.h>
#include <windows.foundation.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

#include "core/wallpaper_layout.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Gc = ABI::Windows::Graphics::Capture;
namespace DirectX = ABI::Windows::Graphics::DirectX;

namespace seventaskbar {
namespace {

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

// Tient le verrou de Direct2D pendant des appels à Direct3D.
class GraphicsLock {
public:
    explicit GraphicsLock(const ComPtr<ID2D1Multithread>& lock) noexcept : lock_(lock.Get()) {
        lock_->Enter();
    }
    ~GraphicsLock() { lock_->Leave(); }
    GraphicsLock(const GraphicsLock&) = delete;
    GraphicsLock& operator=(const GraphicsLock&) = delete;

private:
    ID2D1Multithread* lock_;
};

class WindowCaptureEngine final : public CaptureEngine {
public:
    ~WindowCaptureEngine() override {
        for (auto& [window, capture] : captures_) {
            CloseCapture(capture);
        }
    }

    bool Prepare(const SharedGraphics& graphics) override;
    bool Open(HWND window) override;
    bool Grab(HWND window, const Rect& area, CapturedPart& part) override;
    void Close(HWND window) override {
        if (const auto found = captures_.find(window); found != captures_.end()) {
            CloseCapture(found->second);
            captures_.erase(found);
        }
    }
    void Release() override {
        device_.Reset();
        immediate_.Reset();
        d3d_.Reset();
        lock_.Reset();
    }
    bool Exists(HWND window) const override { return IsWindow(window) != FALSE; }

private:
    struct Capture {
        ComPtr<Gc::IGraphicsCaptureItem> item;
        ComPtr<Gc::IDirect3D11CaptureFramePool> pool;
        ComPtr<Gc::IGraphicsCaptureSession> session;
        ABI::Windows::Graphics::SizeInt32 size{};     // taille des tampons
        ABI::Windows::Graphics::SizeInt32 content{};  // taille de la dernière image
        // Copie de la dernière image : sert aussi quand la fenêtre bouge sans
        // produire d'image nouvelle.
        ComPtr<ID3D11Texture2D> texture;
        UINT textureWidth = 0;
        UINT textureHeight = 0;
        Rect copied;  // zone de la dernière copie
    };

    bool OpenCapture(HWND window, Capture& capture) noexcept;
    static void CloseCapture(Capture& capture) noexcept;

    ComPtr<ID3D11Device> d3d_;
    ComPtr<ID3D11DeviceContext> immediate_;
    ComPtr<ID2D1Multithread> lock_;
    ComPtr<DirectX::Direct3D11::IDirect3DDevice> device_;
    std::map<HWND, Capture> captures_;
};

bool WindowCaptureEngine::Prepare(const SharedGraphics& graphics) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IInspectable> inspectable;
    // Le périphérique de la barre : un second coûterait plus de 40 Mo.
    d3d_ = graphics.device;
    lock_ = graphics.lock;
    if (d3d_) {
        d3d_->GetImmediateContext(&immediate_);
    }
    if (!d3d_ || !lock_ || !immediate_ || FAILED(d3d_.As(&dxgi)) ||
        FAILED(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), &inspectable)) ||
        FAILED(inspectable.As(&device_))) {
        Release();
        return false;
    }
    return true;
}

bool WindowCaptureEngine::Open(HWND window) {
    Capture capture;
    if (!OpenCapture(window, capture)) {
        return false;
    }
    captures_.insert_or_assign(window, std::move(capture));
    return true;
}

bool WindowCaptureEngine::OpenCapture(HWND window, Capture& capture) noexcept {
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
        CloseCapture(capture);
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
        CloseCapture(capture);
        return false;
    }
    return true;
}

void WindowCaptureEngine::CloseCapture(Capture& capture) noexcept {
    CloseObject(capture.session);
    CloseObject(capture.pool);
    capture.session.Reset();
    capture.pool.Reset();
    capture.item.Reset();
    capture.texture.Reset();
}

bool WindowCaptureEngine::Grab(HWND window, const Rect& area, CapturedPart& part) {
    const auto entry = captures_.find(window);
    if (entry == captures_.end()) {
        return false;
    }
    Capture& capture = entry->second;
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
            const GraphicsLock lock(lock_);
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
    if (!changed && region == part.region && region == capture.copied) {
        return false;
    }
    part.region = region;
    part.pixels.reset();
    capture.copied = region;
    const int width = region.right - region.left;
    const int height = region.bottom - region.top;
    if (width <= 0 || height <= 0) {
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
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    auto pixels =
        std::make_shared<std::vector<std::uint8_t>>(row * static_cast<std::size_t>(height));
    ComPtr<ID3D11Texture2D> readable;
    const GraphicsLock lock(lock_);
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
    for (int y = 0; y < height; ++y) {
        std::memcpy(pixels->data() + row * static_cast<std::size_t>(y),
                    static_cast<const std::uint8_t*>(mapped.pData) +
                        static_cast<std::size_t>(mapped.RowPitch) * y,
                    row);
    }
    immediate_->Unmap(readable.Get(), 0);
    part.pixels = std::move(pixels);
    return true;
}

}  // namespace

std::unique_ptr<CaptureEngine> CreateWindowCaptureEngine() {
    return std::make_unique<WindowCaptureEngine>();
}

}  // namespace seventaskbar
