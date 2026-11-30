#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

struct ButtonSize {
    float presence = 1.0f;  // moins de 1 pendant l'apparition ou la disparition
    int preferred = 0;      // largeur souhaitée
    int minimum = 0;        // en dessous, ne rétrécit qu'en dernier recours
};

// Place les boutons entre `left` et `right`, sur toute la hauteur. Un bouton
// occupe la fraction `presence` de sa largeur. Si tout ne tient pas, ceux qui
// sont plus larges que leur minimum (les libellés) rétrécissent d'abord ; au-delà,
// tous rétrécissent dans la même proportion. Les valeurs sont en pixels.
inline std::vector<Rect> LayoutButtons(int left, int right, int height,
                                       const std::vector<ButtonSize>& sizes, int gap) {
    std::vector<Rect> buttons;
    if (sizes.empty() || right <= left) {
        return buttons;
    }
    float total = 0.0f;
    float preferred = 0.0f;
    float minimum = 0.0f;
    for (const ButtonSize& s : sizes) {
        total += s.presence;
        preferred += s.presence * static_cast<float>(s.preferred);
        minimum += s.presence * static_cast<float>(std::min(s.minimum, s.preferred));
    }
    const float gaps = static_cast<float>(gap) * std::max(0.0f, total - 1.0f);
    const float available = static_cast<float>(right - left) - gaps;
    // Part du surplus au-delà du minimum que l'on peut garder, puis échelle.
    float keep = 1.0f;
    float scale = 1.0f;
    if (preferred > available) {
        if (minimum <= available && preferred > minimum) {
            keep = (available - minimum) / (preferred - minimum);
        } else {
            keep = 0.0f;
            scale = minimum > 0.0f ? std::max(0.0f, available / minimum) : 0.0f;
        }
    }

    buttons.reserve(sizes.size());
    float x = static_cast<float>(left);
    for (const ButtonSize& s : sizes) {
        const float low = static_cast<float>(std::min(s.minimum, s.preferred));
        const float width = std::max(
            1.0f,
            std::floor((low + (static_cast<float>(s.preferred) - low) * keep) * scale));
        const float next = x + width * s.presence;
        buttons.push_back({static_cast<int>(std::lround(x)), 0,
                           static_cast<int>(std::lround(next)), height});
        x = next + static_cast<float>(gap) * s.presence;
    }
    return buttons;
}

// Tous les boutons à la même largeur.
inline std::vector<Rect> LayoutButtons(int left, int right, int height,
                                       const std::vector<float>& presence,
                                       int preferredWidth, int gap) {
    std::vector<ButtonSize> sizes;
    sizes.reserve(presence.size());
    for (const float p : presence) {
        sizes.push_back({p, preferredWidth, preferredWidth});
    }
    return LayoutButtons(left, right, height, sizes, gap);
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
