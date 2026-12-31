#pragma once

#include <d2d1_1.h>

#include "render/flyout_paint.h"

namespace seventaskbar {

// Bouton « Masquer » posé sur la barre de Windows : verre bleu coupé net au milieu,
// comme les boutons de Windows 7, une flèche vers le bas et son texte. Dessin original.
// `tab` : languette posée sur le bord de la barre, sans coins ni filet en bas.
void PaintHideButton(ID2D1DeviceContext* context, float width, float height, int dpi,
                     bool tab, bool hover, bool pressed, GlowText& text) noexcept;

}  // namespace seventaskbar
