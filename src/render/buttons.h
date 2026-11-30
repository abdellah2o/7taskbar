#pragma once

#include <d2d1_1.h>

#include "core/geometry.h"
#include "shell/icons.h"

namespace seventaskbar {

struct ButtonVisual {
    Rect bounds;
    IconPtr icon;
    bool active = false;
    bool hover = false;
    bool pressed = false;
};

// Bouton d'une fenêtre ouverte. Apparence provisoire : le rendu façon Windows 7
// arrive avec M3.
void DrawTaskButton(ID2D1DeviceContext* context, const ButtonVisual& button,
                    ID2D1Bitmap1* icon, int iconSize, float line) noexcept;

}  // namespace seventaskbar
