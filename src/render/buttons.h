#pragma once

#include <d2d1_1.h>

#include <string>

#include "core/geometry.h"
#include "render/flyout_paint.h"
#include "shell/icons.h"

namespace seventaskbar {

struct ButtonVisual {
    Rect bounds;
    IconPtr icon;
    bool running = true;     // sans cadre sinon (appli épinglée non lancée)
    bool active = false;
    bool pressed = false;
    float hover = 0.0f;      // 0 à 1, pour le fondu du halo
    float cursorX = 0.0f;    // abscisse du curseur dans la barre, en pixels
    float attention = 0.0f;  // 0 à 1, intensité de l'orange
    int windows = 1;         // au-delà de 1 : effet de pile
    std::wstring label;      // vide : icône seule, centrée
};

// `line` : épaisseur d'un filet en pixels. `icon` peut être nul.
void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line, GlowText* text = nullptr,
                    int dpi = 96) noexcept;

}  // namespace seventaskbar
