#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

// Place les boutons entre `left` et `right`, sur toute la hauteur. `presence`
// vaut 1 par bouton, moins pendant qu'il apparaît ou disparaît : il occupe alors
// cette fraction de sa largeur. Si tout ne tient pas à la largeur préférée, les
// boutons rétrécissent tous d'autant. Les valeurs sont en pixels.
inline std::vector<Rect> LayoutButtons(int left, int right, int height,
                                       const std::vector<float>& presence,
                                       int preferredWidth, int gap) {
    std::vector<Rect> buttons;
    if (presence.empty() || right <= left) {
        return buttons;
    }
    float total = 0.0f;
    for (const float p : presence) {
        total += p;
    }
    float width = static_cast<float>(preferredWidth);
    if (total > 0.0f) {
        const float gaps = static_cast<float>(gap) * std::max(0.0f, total - 1.0f);
        width = std::min(
            width, std::floor((static_cast<float>(right - left) - gaps) / total));
    }
    width = std::max(1.0f, width);

    buttons.reserve(presence.size());
    float x = static_cast<float>(left);
    for (const float p : presence) {
        const float next = x + width * p;
        buttons.push_back({static_cast<int>(std::lround(x)), 0,
                           static_cast<int>(std::lround(next)), height});
        x = next + static_cast<float>(gap) * p;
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

// Pendant un glissement : emplacement dont le centre est le plus proche du
// centre du bouton tiré. `slots` ne doit pas être vide.
inline std::size_t DropIndex(const std::vector<Rect>& slots, int center) noexcept {
    std::size_t best = 0;
    int bestDistance = -1;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const int distance = std::abs((slots[i].left + slots[i].right) / 2 - center);
        if (bestDistance < 0 || distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

}  // namespace seventaskbar
