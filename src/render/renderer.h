#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/buttons.h"
#include "render/notification_paint.h"
#include "render/orb.h"
#include "render/surface.h"
#include "shell/icons.h"

namespace seventaskbar {

// Ce que la barre doit afficher.
struct BarVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    float strength = 1.0f;  // opacité du verre, 0 à 1
    int startZoneWidth = 0;  // pixels, zone du bouton Démarrer à gauche
    OrbState orb = OrbState::Normal;
    int iconSize = 0;  // pixels
    std::vector<ButtonVisual> buttons;
    NotificationVisual notification;
};

// Dessin de la barre.
class Renderer {
public:
    bool Draw(HWND window, int width, int height, const BarVisual& visual, GlowText& text);
    void Discard() noexcept;

private:
    void PaintButtons(ID2D1DeviceContext* context, const BarVisual& visual, float line,
                      GlowText& text);
    // Bitmap Direct2D d'une icône, créé au premier usage.
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext* context, const IconImage& icon);

    CompositionSurface surface_;
    std::unordered_map<std::uint64_t, Microsoft::WRL::ComPtr<ID2D1Bitmap1>> iconCache_;
    std::uint64_t cacheGeneration_ = 0;
};

}  // namespace seventaskbar
