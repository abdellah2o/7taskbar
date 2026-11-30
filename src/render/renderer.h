#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstdint>

#include "render/orb.h"

namespace seventaskbar {

// Ce que la barre doit afficher.
struct BarVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    int startZoneWidth = 0;  // pixels, zone du bouton Démarrer à gauche
    OrbState orb = OrbState::Normal;
};

// Direct2D sur une chaîne d'échange DirectComposition à alpha prémultiplié,
// pour laisser voir le flou du système à travers la barre.
class Renderer {
public:
    // Dessine la barre ; recrée les ressources si nécessaire (taille modifiée,
    // périphérique perdu).
    bool Draw(HWND window, int width, int height, const BarVisual& visual) noexcept;
    void Discard() noexcept;

private:
    bool CreateDevice(HWND window, int width, int height) noexcept;
    bool CreateTargetBitmap() noexcept;
    bool Resize(int width, int height) noexcept;
    void PaintBar(float width, float height, float line, std::uint32_t colorization) noexcept;
    void FillVerticalGradient(const D2D1_RECT_F& rect, const D2D1_GRADIENT_STOP* stops,
                              UINT count) noexcept;

    Microsoft::WRL::ComPtr<ID3D11Device> d3d_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> targetBitmap_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> composition_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> compositionTarget_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace seventaskbar
