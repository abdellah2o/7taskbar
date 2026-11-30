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

// Barre face à une application plein écran (un jeu). Elle reste dessous tant
// que le jeu est ouvert, même si une fenêtre passe un instant devant (chargement
// d'une partie). L'ouverture du menu Démarrer la fait remonter, et elle reste
// alors visible, quelle que soit l'application lancée ensuite, jusqu'au retour
// dans le jeu. Elle revient pour de bon quand le jeu est fermé ou réduit.
// À la fermeture du menu, Windows rend un instant la main au jeu avant
// l'application choisie : le retour au jeu ne compte qu'après `kReturnMs` de
// premier plan continu.
class FullscreenLayer {
public:
    static constexpr long long kReturnMs = 500;

    // Renvoie true si la barre doit être sous le jeu. `nowMs` : horloge monotone.
    constexpr bool Update(bool foregroundFullscreen, bool fullscreenStillOpen,
                          bool startMenuOpen, long long nowMs) noexcept {
        if (!fullscreenStillOpen && !foregroundFullscreen) {
            released_ = false;  // plus de jeu
        } else if (startMenuOpen) {
            released_ = true;
        }
        if (foregroundFullscreen) {
            if (!inGame_) {
                inGame_ = true;
                inGameSince_ = nowMs;
            }
            if (nowMs - inGameSince_ >= kReturnMs) {
                released_ = false;  // vraiment revenu dans le jeu
            }
        } else {
            inGame_ = false;
        }
        return foregroundFullscreen || (fullscreenStillOpen && !released_);
    }

private:
    bool released_ = false;  // le menu Démarrer a été ouvert depuis le jeu
    bool inGame_ = false;
    long long inGameSince_ = 0;
};

// Bande de `height` pixels collée au bord bas de `area`. Sert à la proposition
// envoyée avec ABM_QUERYPOS, puis à recadrer le rectangle que le système a
// ajusté (son bord bas peut remonter, la hauteur doit être rétablie).
constexpr Rect FitBottomBar(const Rect& area, int height) noexcept {
    return {area.left, area.bottom - height, area.right, area.bottom};
}

}  // namespace seventaskbar
