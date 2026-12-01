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

}  // namespace seventaskbar
