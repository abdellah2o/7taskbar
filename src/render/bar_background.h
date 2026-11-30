#pragma once

#include <d2d1_1.h>

#include <cstdint>

namespace seventaskbar {

// Verre de la barre, à dessiner sur un fond transparent (le flou, s'il est
// demandé, vient du système). `line` : épaisseur d'un filet en pixels.
// `strength`, de 0 à 1, dose la teinte, l'ombre et le reflet. Les liserés du bord
// haut restent discrètement visibles même à 0.
void PaintBarBackground(ID2D1DeviceContext* context, float width, float height, float line,
                        std::uint32_t colorization, float strength) noexcept;

// Teinte, assombrissement et reflet du verre de la barre, sur une zone : la
// barre et le panneau des miniatures les partagent pour un rendu identique.
void PaintGlassLayers(ID2D1DeviceContext* context, const D2D1_RECT_F& area,
                      std::uint32_t colorization, float strength) noexcept;

// Verre opaque façon menu d'Open-Shell (mode "color": "openshell") : la
// couleur assombrie avec un dégradé vertical, plus clair en haut et en bas,
// puis un reflet léger. Les liserés sont ajoutés par PaintBarBackground.
// Mesure sur le menu d'Open-Shell (thème Windows 7, Windows 11) : opaque, sa
// couleur vaut en moyenne environ 0,4 fois la couleur choisie.
void PaintMenuGlass(ID2D1DeviceContext* context, float width, float height,
                    std::uint32_t color) noexcept;

}  // namespace seventaskbar
