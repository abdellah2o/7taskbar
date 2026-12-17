#pragma once

#include <optional>

#include "core/geometry.h"

namespace seventaskbar {

// Une fenêtre agrandie vers le bas jusque sous la barre est ramenée au-dessus
// d'elle quand on relâche la souris. Windows ne laisse pas un autre programme
// limiter le redimensionnement pendant le glissement sans injection : la
// correction se fait après coup.
//
// `start` et `end` : rectangle de la fenêtre (GetWindowRect) au début et à la fin
// du glissement ; `frameEnd` : son cadre visible à la fin (DWM, sans les bordures
// invisibles) ; `barTop` : haut de la barre. Renvoie le rectangle à appliquer, ou
// rien s'il n'y a rien à corriger :
// - seulement un redimensionnement dont le bord bas a bougé (un déplacement,
//   ou un agrandissement par le haut ou les côtés, n'est pas touché) ;
// - seulement si le cadre visible finit sous le haut de la barre ;
// - pas si la fenêtre commence elle-même dans la barre ou plus bas (il n'en
//   resterait rien).
constexpr std::optional<Rect> ClampBottomResize(const Rect& start, const Rect& end,
                                                const Rect& frameEnd, int barTop) noexcept {
    const bool resized = (end.right - end.left) != (start.right - start.left) ||
                         (end.bottom - end.top) != (start.bottom - start.top);
    if (!resized || end.bottom == start.bottom || frameEnd.bottom <= barTop ||
        frameEnd.top >= barTop) {
        return std::nullopt;
    }
    Rect clamped = end;
    clamped.bottom -= frameEnd.bottom - barTop;
    return clamped;
}

}  // namespace seventaskbar
