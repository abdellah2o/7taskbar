#pragma once

#include <d2d1_1.h>

#include <vector>

namespace seventaskbar {

// Une fenêtre représentée par une plaque de verre pendant l'aperçu.
struct PeekSheet {
    D2D1_RECT_F rect{};      // contour visible de la fenêtre
    bool active = false;     // bords, reflets et ombre plus marqués
    bool maximized = false;  // seulement les stries : ni bord, ni coins, ni ombre
};

// Les plaques de verre de l'aperçu, de l'arrière vers l'avant. `line` : épaisseur
// d'un filet en pixels. `screen` : l'écran entier dans les coordonnées du dessin,
// auquel les stries du verre sont attachées.
void PaintPeekGlass(ID2D1DeviceContext* context, const std::vector<PeekSheet>& sheets,
                    float line, const D2D1_RECT_F& screen) noexcept;

}  // namespace seventaskbar
