#pragma once

#include <d2d1_1.h>

#include <cstdint>

namespace seventaskbar {

// Verre de la barre, à dessiner sur un fond transparent (le flou vient du
// système). `line` : épaisseur d'un filet en pixels.
void PaintBarBackground(ID2D1DeviceContext* context, float width, float height, float line,
                        std::uint32_t colorization) noexcept;

}  // namespace seventaskbar
