#pragma once

#include <d2d1_1.h>
#include <wrl/client.h>

#include <cstdint>

namespace seventaskbar {

// Verre de la barre, uniforme sur toute la hauteur comme sous Windows 7. `behind` : ce
// qu'il y a derrière elle, déjà flouté et à sa taille ; sans lui, une couche unie à
// poser sur un fond transparent. `effect` : voir AeroGlassImage. `line` : épaisseur d'un
// filet en pixels. `strength`, de 0 à 1, dose le verre ; les liserés du bord haut
// restent discrètement visibles même à 0.
void PaintBarBackground(ID2D1DeviceContext* context, float width, float height, float line,
                        std::uint32_t colorization, float strength, ID2D1Bitmap* behind,
                        Microsoft::WRL::ComPtr<ID2D1Effect>& effect) noexcept;

// Teinte, assombrissement en dégradé et reflet du verre, sur une zone : le
// panneau des miniatures.
void PaintGlassLayers(ID2D1DeviceContext* context, const D2D1_RECT_F& area,
                      std::uint32_t colorization, float strength) noexcept;

}  // namespace seventaskbar
