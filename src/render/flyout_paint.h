#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/thumbnail_layout.h"

namespace seventaskbar {

struct FlyoutItemVisual {
    ThumbnailCell cell;
    std::wstring title;
    bool active = false;
    bool hover = false;
    bool closeHover = false;
};

struct FlyoutVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    // Même verre que la barre : dosage (barOpacity, 0 à 1), fond d'écran flouté
    // déjà calculé (ou nullptr), verre opaque façon menu d'Open-Shell.
    float strength = 1.0f;
    ID2D1Bitmap* backdrop = nullptr;
    std::optional<std::uint32_t> menuGlass;
    float opacity = 1.0f;  // ouverture
    std::vector<FlyoutItemVisual> items;
};

enum class TextAlign { Left, Center };

// Texte Segoe UI 9 pt blanc avec une lueur sombre.
class GlowText {
public:
    // `glow` : sans elle, le texte blanc seul (bouton de langue, comme sous
    // Windows 7).
    void Draw(ID2D1DeviceContext* context, const std::wstring& text, const D2D1_RECT_F& box,
              int dpi, TextAlign align = TextAlign::Left, bool glow = true) noexcept;
    // Largeur du texte sur une ligne, en pixels.
    float Measure(const std::wstring& text, int dpi) noexcept;

private:
    bool Prepare(int dpi) noexcept;
    void Render(ID2D1RenderTarget* target, const std::wstring& text, const D2D1_RECT_F& box,
                int dpi, bool glow) noexcept;

    // Lignes déjà dessinées avec leur lueur.
    struct Cached {
        std::wstring text;
        UINT32 width = 0;
        UINT32 height = 0;
        TextAlign align = TextAlign::Left;
        bool glow = true;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    };
    std::vector<Cached> cache_;
    Microsoft::WRL::ComPtr<ID2D1Device> cacheDevice_;

    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format_;
    int formatDpi_ = 0;
};

// Panneau de verre des miniatures. Les images elles-mêmes sont composées par
// DWM par-dessus ce dessin.
void PaintFlyout(ID2D1DeviceContext* context, const FlyoutVisual& visual, float width,
                 float height, GlowText& text) noexcept;

// Plaque de verre d'une fenêtre pendant l'aperçu (contour, verre et ombre).
// `screen` : l'écran dans les coordonnées du dessin, auquel les reflets du verre
// sont attachés.
void PaintGlassOutline(ID2D1DeviceContext* context, const D2D1_RECT_F& rect, float line,
                       const D2D1_RECT_F& screen) noexcept;

}  // namespace seventaskbar
