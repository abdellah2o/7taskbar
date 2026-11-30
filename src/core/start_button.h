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

// Taille affichée d'un état : taille d'origine, réduite (proportions gardées)
// pour tenir dans la zone du bouton et dans la hauteur de la barre.
constexpr Size FitStartButton(int frameWidth, int frameHeight, int zoneWidth,
                              int barHeight) noexcept {
    if (frameWidth <= 0 || frameHeight <= 0 || zoneWidth <= 0 || barHeight <= 0) {
        return {};
    }
    // Comparaison des rapports sans virgule flottante.
    const bool byHeight = static_cast<long long>(barHeight) * frameWidth <=
                          static_cast<long long>(zoneWidth) * frameHeight;
    if (frameWidth <= zoneWidth && frameHeight <= barHeight) {
        return {frameWidth, frameHeight};
    }
    if (byHeight) {
        return {std::max(1, static_cast<int>(static_cast<long long>(frameWidth) * barHeight /
                                             frameHeight)),
                barHeight};
    }
    return {zoneWidth, std::max(1, static_cast<int>(static_cast<long long>(frameHeight) *
                                                    zoneWidth / frameWidth))};
}

}  // namespace seventaskbar
