#pragma once

#include <algorithm>
#include <vector>

#include "core/geometry.h"
#include "core/jump_menu_layout.h"

namespace seventaskbar {

// Panneau des icônes cachées (flèche de la zone de notification), façon
// Windows 7 : même cadre que le menu des boutons, les icônes en grille, puis une
// bande séparée en bas avec l'icône qui fait remonter la barre de Windows.
// Dimensions en unités indépendantes du DPI.
inline constexpr int kOverflowCellDip = 40;
inline constexpr int kOverflowIconDip = 16;
inline constexpr int kOverflowPadDip = 6;     // autour de la grille
inline constexpr int kOverflowStripDip = 36;  // hauteur de la bande du bas
inline constexpr int kOverflowMaxColumns = 5;
inline constexpr int kOverflowMinColumns = 2;  // largeur minimale du panneau

struct OverflowLayout {
    int width = 0;
    int height = 0;
    Rect panel;               // panneau clair
    std::vector<Rect> cells;  // une case par icône, ligne par ligne
    Rect strip;               // bande du bas
    Rect nativeCell;          // icône « barre de Windows », centrée dans la bande
};

// Colonnes de la grille : un carré autant que possible, 5 au plus.
constexpr int OverflowColumns(int count) noexcept {
    int columns = 1;
    while (columns * columns < count && columns < kOverflowMaxColumns) {
        ++columns;
    }
    return count <= 0 ? 0 : columns;
}

inline OverflowLayout LayoutOverflow(int count, int dpi) {
    OverflowLayout layout;
    const int frame = ScaleDip(kJumpFrameDip, dpi);
    const int pad = ScaleDip(kOverflowPadDip, dpi);
    const int cell = ScaleDip(kOverflowCellDip, dpi);
    const int strip = ScaleDip(kOverflowStripDip, dpi);
    const int columns = OverflowColumns(count);
    const int rows = columns > 0 ? (count + columns - 1) / columns : 0;
    const int gridWidth = std::max(columns, kOverflowMinColumns) * cell;
    const int gridHeight = rows > 0 ? rows * cell + 2 * pad : 0;
    layout.width = 2 * frame + 2 * pad + gridWidth;
    layout.height = 2 * frame + gridHeight + strip;
    layout.panel = {frame, frame, layout.width - frame, layout.height - frame};
    // Grille centrée dans le panneau.
    const int left = frame + pad + (gridWidth - columns * cell) / 2;
    for (int i = 0; i < count; ++i) {
        const int column = i % columns;
        const int row = i / columns;
        const int x = left + column * cell;
        const int y = frame + pad + row * cell;
        layout.cells.push_back({x, y, x + cell, y + cell});
    }
    layout.strip = {frame, frame + gridHeight, layout.width - frame, layout.height - frame};
    const int middle = (layout.strip.left + layout.strip.right) / 2;
    const int nativeHeight = strip - 2 * ScaleDip(4, dpi);
    const int nativeTop = layout.strip.top + (strip - nativeHeight) / 2;
    layout.nativeCell = {middle - cell / 2, nativeTop, middle - cell / 2 + cell,
                         nativeTop + nativeHeight};
    return layout;
}

// Élément sous le point : indice d'icône, kOverflowNativeHit pour l'icône de la
// bande, ou -1.
inline constexpr int kOverflowNativeHit = -2;

inline int OverflowHitTest(const OverflowLayout& layout, int x, int y) noexcept {
    const auto inside = [x, y](const Rect& r) {
        return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
    };
    for (std::size_t i = 0; i < layout.cells.size(); ++i) {
        if (inside(layout.cells[i])) {
            return static_cast<int>(i);
        }
    }
    return inside(layout.nativeCell) ? kOverflowNativeHit : -1;
}

}  // namespace seventaskbar
