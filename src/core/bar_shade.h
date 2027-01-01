#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

#include "core/geometry.h"
#include "core/start_button.h"

namespace seventaskbar {

// Voile noir aux deux bouts de la barre de Windows 7, sous le bouton Démarrer et sous la
// zone de droite, qui s'efface vers le milieu. Relevé colonne par colonne devant sept
// fonds unis : le même partout, et de haut en bas sous les deux filets
// (docs/calibrage-win7.md).
struct ShadeStop {
    float distance;  // unités, depuis le bord de la partie pleine
    float opacity;
};
inline constexpr std::array<ShadeStop, 9> kBarShadeStops{{{0.0f, 0.228f},
                                                          {1.5f, 0.228f},
                                                          {6.5f, 0.207f},
                                                          {12.5f, 0.174f},
                                                          {18.5f, 0.138f},
                                                          {24.5f, 0.094f},
                                                          {30.5f, 0.051f},
                                                          {36.5f, 0.021f},
                                                          {42.0f, 0.0f}}};
inline constexpr float kBarShadeFadeDip = kBarShadeStops.back().distance;
// Vide entre la partie pleine de droite et le premier élément de la zone.
inline constexpr int kBarShadeGapDip = 5;

constexpr float BarShadeAt(float distance) noexcept {
    if (distance <= 0.0f) {
        return kBarShadeStops.front().opacity;
    }
    for (std::size_t i = 1; i < kBarShadeStops.size(); ++i) {
        const ShadeStop& a = kBarShadeStops[i - 1];
        const ShadeStop& b = kBarShadeStops[i];
        if (distance < b.distance) {
            return a.opacity +
                   (b.opacity - a.opacity) * (distance - a.distance) / (b.distance - a.distance);
        }
    }
    return 0.0f;
}

// Parties pleines, en pixels : de 0 à `left`, et de `right` à `stop`.
// `right` <= `left` : pas de voile.
struct BarEnds {
    int left = 0;
    int right = 0;
    // Bord gauche du bouton « Afficher le bureau », qui a son propre cadre : ni voile ni
    // filets au-delà. 0 : pas de bouton.
    int stop = 0;
};

// `zoneLeft` : bord gauche du premier élément de la zone de droite ; `stop` : voir BarEnds.
constexpr BarEnds BarEndsFor(int startZoneWidth, int zoneLeft, int stop, int dpi) noexcept {
    return {std::max(0, startZoneWidth - ScaleDip(kStartButtonGapDip, dpi)),
            zoneLeft - ScaleDip(kBarShadeGapDip, dpi), stop};
}

}  // namespace seventaskbar
