#pragma once

namespace seventaskbar {

inline constexpr int kBaseDpi = 96;

// Convertit une longueur en unités indépendantes du DPI en pixels physiques,
// arrondie au plus proche (valeurs positives uniquement).
constexpr int ScaleDip(int dip, int dpi) noexcept {
    return (dip * dpi + kBaseDpi / 2) / kBaseDpi;
}

struct Rect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    friend constexpr bool operator==(const Rect&, const Rect&) = default;
};

struct Size {
    int width = 0;
    int height = 0;

    friend constexpr bool operator==(const Size&, const Size&) = default;
};

// `window` recouvre entièrement `area` (fenêtre en plein écran sur un écran).
constexpr bool Covers(const Rect& window, const Rect& area) noexcept {
    return area.right > area.left && area.bottom > area.top && window.left <= area.left &&
           window.top <= area.top && window.right >= area.right &&
           window.bottom >= area.bottom;
}

// Barre face à une application plein écran : elle reste dessous tant que
// l'application est là (au premier plan, ou ouverte et non réduite même si une
// autre fenêtre passe un instant devant), sauf quand le menu Démarrer est
// ouvert. Elle revient au-dessus quand l'application est fermée ou réduite.
constexpr bool StayBelowFullscreen(bool foregroundFullscreen, bool fullscreenStillOpen,
                                   bool startMenuOpen) noexcept {
    return !startMenuOpen && (foregroundFullscreen || fullscreenStillOpen);
}

// Bande de `height` pixels collée au bord bas de `area`. Sert à la proposition
// envoyée avec ABM_QUERYPOS, puis à recadrer le rectangle que le système a
// ajusté (son bord bas peut remonter, la hauteur doit être rétablie).
constexpr Rect FitBottomBar(const Rect& area, int height) noexcept {
    return {area.left, area.bottom - height, area.right, area.bottom};
}

}  // namespace seventaskbar
