#pragma once

#include <d2d1_1.h>

#include <cstdint>

namespace seventaskbar {

// Verre de la barre, à dessiner sur un fond transparent (le flou, s'il est
// demandé, vient du système). `strength`, de 0 à 1, dose la teinte et l'ombre,
// uniformes sur toute la hauteur comme sous Windows 7. Pas de liseré sur le
// bord haut (voir bar_background.cpp).
void PaintBarBackground(ID2D1DeviceContext* context, float width, float height,
                        std::uint32_t colorization, float strength) noexcept;

// Teinte, assombrissement en dégradé et reflet du verre, sur une zone : le
// panneau des miniatures.
void PaintGlassLayers(ID2D1DeviceContext* context, const D2D1_RECT_F& area,
                      std::uint32_t colorization, float strength) noexcept;

// Verre opaque façon menu d'Open-Shell (mode "color": "openshell") : la
// couleur assombrie avec un dégradé vertical, plus clair en haut et en bas,
// puis un reflet léger.
// Mesure sur le menu d'Open-Shell (thème Windows 7, Windows 11) : opaque, sa
// couleur vaut en moyenne environ 0,4 fois la couleur choisie.
void PaintMenuGlass(ID2D1DeviceContext* context, float width, float height,
                    std::uint32_t color) noexcept;

}  // namespace seventaskbar
