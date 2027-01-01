#pragma once

#include <d2d1_1.h>

namespace seventaskbar {

// Bouton « Afficher le bureau » de Windows 7, à poser sur le verre nu de la barre : ni ses
// filets du haut, ni le voile de ses bouts (BarEnds::stop).
void PaintShowDesktop(ID2D1DeviceContext* context, const D2D1_RECT_F& box, float line,
                      bool hover, bool pressed) noexcept;

}  // namespace seventaskbar
