#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

// Place `count` boutons entre `left` et `right`, sur toute la hauteur. S'ils ne
// tiennent pas à leur largeur préférée, ils rétrécissent tous d'autant.
// Toutes les valeurs sont en pixels.
inline std::vector<Rect> LayoutButtons(int left, int right, int height, std::size_t count,
                                       int preferredWidth, int gap) {
    std::vector<Rect> buttons;
    if (count == 0 || right <= left) {
        return buttons;
    }
    const int n = static_cast<int>(count);
    const int fitted = (right - left - gap * (n - 1)) / n;
    const int width = std::max(1, std::min(preferredWidth, fitted));
    buttons.reserve(count);
    for (int i = 0, x = left; i < n; ++i, x += width + gap) {
        buttons.push_back({x, 0, x + width, height});
    }
    return buttons;
}

// Index du rectangle contenant le point (bords droit et bas exclus).
inline std::optional<std::size_t> HitTest(const std::vector<Rect>& rects, int x,
                                          int y) noexcept {
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const Rect& r = rects[i];
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            return i;
        }
    }
    return std::nullopt;
}

}  // namespace seventaskbar
