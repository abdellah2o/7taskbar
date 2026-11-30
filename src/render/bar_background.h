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

}  // namespace seventaskbar
