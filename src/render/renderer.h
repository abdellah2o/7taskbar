#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/buttons.h"
#include "render/orb.h"
#include "shell/icons.h"

namespace seventaskbar {

// Ce que la barre doit afficher.
struct BarVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    int startZoneWidth = 0;  // pixels, zone du bouton Démarrer à gauche
    OrbState orb = OrbState::Normal;
    int iconSize = 0;  // pixels
    std::vector<ButtonVisual> buttons;
};

// Direct2D sur une chaîne d'échange DirectComposition à alpha prémultiplié,
// pour laisser voir le flou du système à travers la barre.
class Renderer {
public:
    // Dessine la barre ; recrée les ressources si nécessaire (taille modifiée,
    // périphérique perdu).
    bool Draw(HWND window, int width, int height, const BarVisual& visual);
    void Discard() noexcept;

private:
    bool CreateDevice(HWND window, int width, int height) noexcept;
    bool CreateTargetBitmap() noexcept;
    bool Resize(int width, int height) noexcept;
    void PaintBar(float width, float height, float line, std::uint32_t colorization) noexcept;
    void PaintButtons(const BarVisual& visual, float line);
    // Bitmap Direct2D d'une icône, créé au premier usage.
    ID2D1Bitmap1* IconBitmap(const IconImage& icon);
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
    std::unordered_map<std::uint64_t, Microsoft::WRL::ComPtr<ID2D1Bitmap1>> iconCache_;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace seventaskbar
