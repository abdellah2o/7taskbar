#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstdint>
#include <functional>
#include <memory>

namespace seventaskbar {

struct GraphicsDevice;

// Le périphérique Direct3D de toutes les surfaces, pour d'autres usages (capture
// des fenêtres) : un second périphérique coûterait des dizaines de mégaoctets.
struct SharedGraphics {
    Microsoft::WRL::ComPtr<ID3D11Device> device;  // nul s'il ne peut pas être créé
    // À tenir pendant les appels à Direct3D depuis un autre fil que celui
    // d'interface : Direct2D s'en sert aussi (Enter, Leave).
    Microsoft::WRL::ComPtr<ID2D1Multithread> lock;
};
// Réservé au fil d'interface ; le résultat peut servir sur un autre.
SharedGraphics AcquireSharedGraphics() noexcept;

// Surface Direct2D d'une fenêtre, sur une chaîne d'échange DirectComposition à
// alpha prémultiplié (le flou du système reste visible à travers). La fenêtre
// doit avoir WS_EX_NOREDIRECTIONBITMAP.
// Toutes les surfaces partagent le même périphérique graphique : chacun coûte
// des dizaines de mégaoctets. Réservé au fil d'interface.
class CompositionSurface {
public:
    CompositionSurface() = default;
    ~CompositionSurface() { Discard(); }
    CompositionSurface(const CompositionSurface&) = delete;
    CompositionSurface& operator=(const CompositionSurface&) = delete;

    // Efface en transparent, appelle `paint` puis présente. Recrée les
    // ressources si nécessaire (taille modifiée, périphérique perdu).
    // Le contexte reste à 96 DPI : on dessine en pixels physiques.
    bool Draw(HWND window, int width, int height,
              const std::function<void(ID2D1DeviceContext*)>& paint);
    void Discard() noexcept;
    // Opacité de l'ensemble, appliquée par le compositeur sans redessiner.
    void SetOpacity(float opacity) noexcept;
    // Change à chaque nouveau périphérique : les bitmaps créés avant sont alors
    // inutilisables.
    std::uint64_t generation() const noexcept { return generation_; }

private:
    bool CreateDevice(HWND window, int width, int height) noexcept;
    bool CreateTargetBitmap() noexcept;
    bool Resize(int width, int height) noexcept;

    std::shared_ptr<GraphicsDevice> device_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> targetBitmap_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> compositionTarget_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
    Microsoft::WRL::ComPtr<IDCompositionEffectGroup> effect_;
    float opacity_ = 1.0f;
    std::uint64_t generation_ = 0;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace seventaskbar
