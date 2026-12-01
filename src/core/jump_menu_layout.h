#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

// Menu d'un bouton façon Windows 7 : un cadre de verre autour d'un panneau clair,
// une ligne par entrée (pictogramme puis texte). Dimensions en unités
// indépendantes du DPI.
inline constexpr int kJumpFrameDip = 8;        // verre autour du panneau
inline constexpr int kJumpPanelPadDip = 3;     // marge dans le panneau
inline constexpr int kJumpItemHeightDip = 26;  // hauteur d'une entrée
inline constexpr int kJumpItemPadDip = 6;      // avant le pictogramme
inline constexpr int kJumpGlyphDip = 16;       // pictogramme
inline constexpr int kJumpTextGapDip = 9;      // entre pictogramme et texte
inline constexpr int kJumpTextPadDip = 18;     // après le texte
inline constexpr int kJumpMinWidthDip = 220;
inline constexpr int kJumpMaxWidthDip = 340;
inline constexpr int kJumpGapDip = 4;  // entre le menu et la barre

struct JumpMenuLayout {
    int width = 0;
    int height = 0;
    Rect panel;               // panneau clair
    std::vector<Rect> items;  // une ligne par entrée
    std::vector<Rect> glyphs;
    std::vector<Rect> texts;
};

// `textWidths` : largeur de chaque texte en pixels. La largeur du menu suit le
// texte le plus long, entre les bornes ci-dessus (au-delà, le texte est abrégé).
inline JumpMenuLayout LayoutJumpMenu(const std::vector<int>& textWidths, int dpi) {
    JumpMenuLayout layout;
    const int frame = ScaleDip(kJumpFrameDip, dpi);
    const int pad = ScaleDip(kJumpPanelPadDip, dpi);
    const int itemHeight = ScaleDip(kJumpItemHeightDip, dpi);
    const int itemPad = ScaleDip(kJumpItemPadDip, dpi);
    const int glyph = ScaleDip(kJumpGlyphDip, dpi);
    const int gap = ScaleDip(kJumpTextGapDip, dpi);
    const int textPad = ScaleDip(kJumpTextPadDip, dpi);

    int widest = 0;
    for (const int width : textWidths) {
        widest = std::max(widest, width);
    }
    const int content = itemPad + glyph + gap + widest + textPad;
    layout.width = std::clamp(content + 2 * (frame + pad), ScaleDip(kJumpMinWidthDip, dpi),
                              ScaleDip(kJumpMaxWidthDip, dpi));
    const int count = static_cast<int>(textWidths.size());
    layout.height = 2 * (frame + pad) + count * itemHeight;
    layout.panel = {frame, frame, layout.width - frame, layout.height - frame};

    const int left = frame + pad;
    const int right = layout.width - frame - pad;
    for (int i = 0; i < count; ++i) {
        const int top = frame + pad + i * itemHeight;
        layout.items.push_back({left, top, right, top + itemHeight});
        const int glyphLeft = left + itemPad;
        const int glyphTop = top + (itemHeight - glyph) / 2;
        layout.glyphs.push_back({glyphLeft, glyphTop, glyphLeft + glyph, glyphTop + glyph});
        layout.texts.push_back({glyphLeft + glyph + gap, top, right - itemPad, top + itemHeight});
    }
    return layout;
}

// Entrée sous le point (coordonnées du menu), ou -1.
inline int JumpMenuItemAt(const JumpMenuLayout& layout, int x, int y) noexcept {
    for (std::size_t i = 0; i < layout.items.size(); ++i) {
        const Rect& r = layout.items[i];
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// Coin haut gauche du menu à l'écran : centré sur le bouton, juste au-dessus de
// la barre (`barTop`), sans dépasser de l'écran (`monitor`) de côté ni en haut.
struct JumpMenuOrigin {
    int x = 0;
    int y = 0;
};

inline JumpMenuOrigin PlaceJumpMenu(const Rect& button, int barTop, const Rect& monitor, int width,
                           int height, int dpi) noexcept {
    const int center = (button.left + button.right) / 2;
    const int x = std::clamp(center - width / 2, monitor.left,
                             std::max(monitor.left, monitor.right - width));
    const int y = std::max(monitor.top, barTop - ScaleDip(kJumpGapDip, dpi) - height);
    return {x, y};
}

// Entrée suivante au clavier (`step` : +1 ou -1), en bouclant ; depuis -1, la
// première (ou la dernière vers le haut).
constexpr int StepJumpMenu(int current, int step, int count) noexcept {
    if (count <= 0) {
        return -1;
    }
    if (current < 0) {
        return step > 0 ? 0 : count - 1;
    }
    return ((current + step) % count + count) % count;
}

}  // namespace seventaskbar
