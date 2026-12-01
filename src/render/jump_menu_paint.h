#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

// Pictogrammes du menu d'un bouton, tous dessinés par code.
enum class JumpGlyph { AppIcon, Pin, Unpin, Minimize, Restore, Close };

struct JumpMenuItemVisual {
    Rect bounds;  // ligne entière
    Rect glyph;
    Rect text;
    std::wstring label;
    JumpGlyph glyphKind = JumpGlyph::AppIcon;
    ID2D1Bitmap* appIcon = nullptr;  // pour JumpGlyph::AppIcon
    bool hover = false;
};

struct JumpMenuVisual {
    int dpi = 96;
    std::uint32_t colorization = 0xFF3A6EA5u;
    Rect panel;
    float opacity = 1.0f;  // ouverture en fondu
    float offset = 0.0f;   // glissement vers le haut à l'ouverture, en pixels
    std::vector<JumpMenuItemVisual> items;
};

// Texte sombre des entrées : Segoe UI 9 pt, abrégé par « … » s'il déborde.
class JumpMenuText {
public:
    void Draw(ID2D1DeviceContext* context, const std::wstring& text, const D2D1_RECT_F& box,
              int dpi) noexcept;
    // Largeur du texte sur une ligne, en pixels.
    float Measure(const std::wstring& text, int dpi) noexcept;

private:
    bool Prepare(int dpi) noexcept;

    Microsoft::WRL::ComPtr<IDWriteFactory> factory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format_;
    Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis_;
    int formatDpi_ = 0;
};

// Cadre de verre, panneau clair, entrée survolée, pictogrammes et textes.
void PaintJumpMenu(ID2D1DeviceContext* context, const JumpMenuVisual& visual, float width,
                   float height, JumpMenuText& text) noexcept;

// Briques communes avec le panneau des icônes cachées.
// Cadre de verre de toute la fenêtre, puis le panneau clair.
void PaintJumpFrame(ID2D1DeviceContext* context, int dpi, std::uint32_t colorization,
                    const Rect& panel, float width, float height) noexcept;
// Pastille bleu clair d'un élément survolé (`pressed` : plus soutenue).
void PaintJumpHover(ID2D1DeviceContext* context, const Rect& box, int dpi,
                    bool pressed = false) noexcept;
// Case d'une icône du panneau des icônes cachées, comme sous Windows 7 :
// survolée, un filet gris fin de chaque côté ; enfoncée, un creux grisé
// rectangulaire, plus sombre sur les bords.
void PaintPanelCellHover(ID2D1DeviceContext* context, const Rect& cell, int dpi,
                         bool pressed) noexcept;
// Bande du bas du panneau des icônes cachées : un peu bleutée, filet au-dessus.
void PaintOverflowStrip(ID2D1DeviceContext* context, const Rect& strip, const Rect& panel,
                        int dpi) noexcept;
// Pictogramme « afficher la barre de Windows » : une barre des tâches miniature
// et une flèche vers le haut. `box` : carré du pictogramme.
void PaintNativeBarGlyph(ID2D1DeviceContext* context, const Rect& box, int dpi) noexcept;
// Icône d'application sur le panneau clair. `light` : icône surtout blanche (voir
// MostlyLight), dessinée sur un contour sombre pour rester lisible.
void PaintPanelIcon(ID2D1DeviceContext* context, ID2D1Bitmap* icon, const D2D1_RECT_F& box,
                    int dpi, bool light) noexcept;

}  // namespace seventaskbar
