#pragma once

#include <algorithm>

#include "core/geometry.h"

namespace seventaskbar {

// Image de bouton Démarrer au format d'Open-Shell : trois états empilés de haut
// en bas (normal, survol, appui). Une image dont la hauteur n'est pas un
// multiple de trois est prise d'un seul tenant pour les trois états.
// `state` : 0 normal, 1 survol, 2 appui. Rectangle source, en pixels de l'image.
constexpr Rect StartButtonFrame(int width, int height, int state) noexcept {
    if (width <= 0 || height <= 0) {
        return {};
    }
    if (height % 3 != 0) {
        return {0, 0, width, height};
    }
    const int frame = height / 3;
    const int index = std::clamp(state, 0, 2);
    return {0, index * frame, width, (index + 1) * frame};
}

// Taille affichée d'un état. Les images d'Open-Shell ont une large marge
// transparente (où se dessine la lueur du survol) : l'orbe de 66 px n'en occupe
// que 42. L'image garde donc sa taille d'origine tant qu'elle tient dans la
// largeur de la zone et ne dépasse pas d'un tiers la hauteur de la barre ;
// centrée, seule sa marge est coupée. Au-delà, elle est réduite (proportions
// gardées).
constexpr Size FitStartButton(int frameWidth, int frameHeight, int zoneWidth,
                              int barHeight) noexcept {
    if (frameWidth <= 0 || frameHeight <= 0 || zoneWidth <= 0 || barHeight <= 0) {
        return {};
    }
    const long long maxHeight = barHeight + barHeight / 3;
    // Le plus contraignant des deux rapports, comparé sans virgule flottante.
    const bool byWidth = static_cast<long long>(zoneWidth) * frameHeight <=
                         maxHeight * frameWidth;
    if (frameWidth <= zoneWidth && frameHeight <= maxHeight) {
        return {frameWidth, frameHeight};
    }
    if (byWidth) {
        return {zoneWidth, std::max(1, static_cast<int>(static_cast<long long>(frameHeight) *
                                                        zoneWidth / frameWidth))};
    }
    return {std::max(1, static_cast<int>(static_cast<long long>(frameWidth) * maxHeight /
                                         frameHeight)),
            static_cast<int>(maxHeight)};
}

// Milieu du bouton dans sa zone, en pixels. Relevé sous Windows 7 : un bouton de 54 unités
// contre le bord de l'écran, puis 5 de vide avant le premier bouton de la barre, soit les
// 59 de la zone.
inline constexpr int kStartButtonGapDip = 5;
constexpr float StartButtonCenter(int zoneWidth, int dpi) noexcept {
    return static_cast<float>(std::max(0, zoneWidth - ScaleDip(kStartButtonGapDip, dpi))) * 0.5f;
}

}  // namespace seventaskbar
