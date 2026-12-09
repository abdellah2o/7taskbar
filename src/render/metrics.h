#pragma once

#include <algorithm>

#include "core/geometry.h"

// Dimensions de la barre, en unités indépendantes du DPI.
namespace seventaskbar {

inline constexpr int kBarHeightDip = 40;
// Mesuré sur la barre de Windows 7 à 100 % : premier bouton à 59, boutons de
// 60 (avec des icônes de 32) séparés de 2.
inline constexpr int kStartZoneWidthDip = 59;
inline constexpr int kButtonWidthDip = 60;
inline constexpr int kButtonGapDip = 2;
inline constexpr int kIconSizeDip = 32;
// Mode libellés.
inline constexpr int kLabelIconSizeDip = 24;
inline constexpr int kLabelButtonWidthDip = 160;
// Rayon de l'orbe rapporté à la hauteur : laisse la place au halo de survol.
inline constexpr float kOrbRadiusRatio = 0.38f;

// Épaisseur d'un filet en pixels physiques (1 à 125 %, 2 à 150 %).
constexpr float LineWidth(int dpi) noexcept {
    return static_cast<float>(std::max(1, ScaleDip(1, dpi)));
}

}  // namespace seventaskbar
