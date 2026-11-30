#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

struct Size {
    int width = 0;
    int height = 0;

    friend constexpr bool operator==(const Size&, const Size&) = default;
};

// Dimensions en pixels.
struct ThumbnailMetrics {
    int maxWidth = 200;     // image d'une miniature
    int maxHeight = 120;
    int minWidth = 80;      // en dessous, on préfère une liste
    int titleHeight = 22;
    int padding = 8;        // autour du contenu de chaque case
    int margin = 6;         // entre le bord du panneau et les cases
    int closeSize = 16;
};

// Positions relatives au coin haut-gauche du panneau.
struct ThumbnailCell {
    Rect cell;
    Rect title;
    Rect image;  // aux proportions de la fenêtre, centrée dans sa zone
    Rect close;
};

struct ThumbnailLayout {
    Rect panel;  // en coordonnées d'écran
    std::vector<ThumbnailCell> cells;
};

// Réduit `source` pour tenir dans `box` en gardant ses proportions, sans
// jamais agrandir.
constexpr Size FitInside(const Size& source, const Size& box) noexcept {
    if (source.width <= 0 || source.height <= 0) {
        return box;
    }
    if (source.width <= box.width && source.height <= box.height) {
        return source;
    }
    // Compare les rapports sans nombres à virgule.
    const long long byWidth = static_cast<long long>(source.height) * box.width;
    const long long byHeight = static_cast<long long>(source.width) * box.height;
    if (byWidth <= byHeight) {
        return {box.width, std::max(1, static_cast<int>(byWidth / source.width))};
    }
    return {std::max(1, static_cast<int>(byHeight / source.height)), box.height};
}

// Place les miniatures dans un panneau centré sur `anchorX`, posé sur `bottom`,
// sans sortir de `screen`. Renvoie nullopt s'il y en a trop pour rester
// lisibles.
inline std::optional<ThumbnailLayout> LayoutThumbnails(const std::vector<Size>& sources,
                                                       const ThumbnailMetrics& m,
                                                       int anchorX, int bottom,
                                                       const Rect& screen) {
    if (sources.empty()) {
        return std::nullopt;
    }
    const int count = static_cast<int>(sources.size());
    const int available = screen.right - screen.left - 2 * m.margin;
    const int imageWidth = std::min(m.maxWidth, available / count - 2 * m.padding);
    if (imageWidth < m.minWidth) {
        return std::nullopt;
    }
    // La zone d'image rétrécit en hauteur dans les mêmes proportions.
    const int imageHeight = m.maxHeight * imageWidth / m.maxWidth;

    const int cellWidth = imageWidth + 2 * m.padding;
    const int cellHeight = m.titleHeight + imageHeight + 2 * m.padding;
    const int panelWidth = count * cellWidth + 2 * m.margin;
    const int panelHeight = cellHeight + 2 * m.margin;
    const int left = std::clamp(anchorX - panelWidth / 2, screen.left,
                                std::max(screen.left, screen.right - panelWidth));

    ThumbnailLayout layout;
    layout.panel = {left, bottom - panelHeight, left + panelWidth, bottom};
    layout.cells.reserve(sources.size());
    for (int i = 0; i < count; ++i) {
        ThumbnailCell cell;
        const int x = m.margin + i * cellWidth;
        cell.cell = {x, m.margin, x + cellWidth, m.margin + cellHeight};
        const int top = cell.cell.top + m.padding;
        cell.title = {x + m.padding, top, x + cellWidth - m.padding, top + m.titleHeight};
        const int closeTop = top + (m.titleHeight - m.closeSize) / 2;
        cell.close = {cell.title.right - m.closeSize, closeTop, cell.title.right,
                      closeTop + m.closeSize};
        const Size image =
            FitInside(sources[static_cast<std::size_t>(i)], {imageWidth, imageHeight});
        const int imageLeft = x + m.padding + (imageWidth - image.width) / 2;
        const int imageTop = cell.title.bottom + (imageHeight - image.height) / 2;
        cell.image = {imageLeft, imageTop, imageLeft + image.width,
                      imageTop + image.height};
        layout.cells.push_back(cell);
    }
    return layout;
}

}  // namespace seventaskbar
