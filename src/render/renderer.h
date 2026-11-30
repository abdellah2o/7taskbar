#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "render/buttons.h"
#include "render/notification_paint.h"
#include "render/orb.h"
#include "render/surface.h"
#include "shell/icons.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Ce que la barre doit afficher.
struct BarVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    float strength = 1.0f;  // opacité du verre, 0 à 1
    // Mode "color": "openshell" : verre opaque façon menu d'Open-Shell, dans
    // cette couleur (0xAARRGGBB) ; le fond d'écran n'est alors pas dessiné.
    std::optional<std::uint32_t> menuGlass;
    // Flou calculé : la zone du fond d'écran lue autour de la barre, la position
    // de la barre sur l'écran et l'écart type en pixels (0 = net). Sans image,
    // le fond reste transparent.
    const WallpaperStrip* wallpaper = nullptr;
    int barLeft = 0;
    int barTop = 0;
    float blurSigma = 0.0f;
    int startZoneWidth = 0;  // pixels, zone du bouton Démarrer à gauche
    OrbState orb = OrbState::Normal;
    // Fondus du bouton Démarrer, de 0 à 1 : survol et appui.
    float orbHover = 0.0f;
    float orbPress = 0.0f;
    // Image du bouton Démarrer d'Open-Shell (trois états empilés), sinon l'orbe.
    IconPtr startImage;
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
    void PaintStartImage(ID2D1DeviceContext* context, const BarVisual& visual,
                         int barHeight);
    // Bitmap Direct2D d'une icône, créé au premier usage.
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext* context, const IconImage& icon);
    // Fond d'écran flouté à la taille de la barre, recalculé seulement quand
    // l'image, le flou, la taille ou la position changent.
    ID2D1Bitmap1* Backdrop(ID2D1DeviceContext* context, const BarVisual& visual, int width,
                           int height);

    CompositionSurface surface_;
    std::unordered_map<std::uint64_t, Microsoft::WRL::ComPtr<ID2D1Bitmap1>> iconCache_;
    std::uint64_t cacheGeneration_ = 0;
    struct BackdropKey {
        std::uint64_t strip = 0;
        float sigma = 0.0f;
        int left = 0;
        int top = 0;
        int width = 0;
        int height = 0;
        friend bool operator==(const BackdropKey&, const BackdropKey&) = default;
    };
    BackdropKey backdropKey_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> backdrop_;
};

}  // namespace seventaskbar
