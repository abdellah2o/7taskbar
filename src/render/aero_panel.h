#pragma once

#include <d2d1_1.h>

#include <cstdint>

#include "core/geometry.h"

namespace seventaskbar {

// Fenêtre de verre de Windows 7 autour d'un panneau blanc à bande basse bleutée : le
// cadre commun au volume et au calendrier (mesures : docs/volets.md).
struct AeroPanelStyle {
    int dpi = 96;
    std::uint32_t colorization = 0xFF74B8FCu;
    // Ce qu'il y a derrière la fenêtre, déjà flouté, à la taille du cadre ; sans lui, un
    // verre uni.
    ID2D1Bitmap* behind = nullptr;
};

void PaintAeroPanel(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                    const Size& dip) noexcept;

}  // namespace seventaskbar
