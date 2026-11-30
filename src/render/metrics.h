#pragma once

#include <algorithm>

#include "core/geometry.h"

// Dimensions de la barre, en unités indépendantes du DPI.
namespace seventaskbar {

inline constexpr int kBarHeightDip = 40;
inline constexpr int kStartZoneWidthDip = 56;
inline constexpr int kButtonWidthDip = 56;
inline constexpr int kButtonGapDip = 1;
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
