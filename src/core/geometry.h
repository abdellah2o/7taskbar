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

// Ce qui est au premier plan pendant qu'un jeu en plein écran est ouvert.
enum class FullscreenFocus {
    Game,       // le jeu
    Neutral,    // une autre fenêtre du même programme, l'une des nôtres, ou aucune
    StartMenu,
    Other,      // une autre application
};

// Barre face à une application plein écran (un jeu), comme celle de Windows : dessous
// tant que le jeu est devant, au-dessus dès qu'une autre application y passe (Alt+Tab),
// ou que le jeu est fermé ou réduit. Une fenêtre du jeu lui-même ne change rien.
// Deux délais évitent les clignotements : une autre application ne compte qu'après
// `kLeaveMs` (un jeu cède parfois la main un instant), le menu Démarrer tout de suite ; et
// un retour au jeu ne compte qu'après `kReturnMs`, car à la fermeture de ce menu,
// Windows lui rend un instant la main avant l'application choisie.
class FullscreenLayer {
public:
    static constexpr long long kLeaveMs = 300;
    static constexpr long long kReturnMs = 500;

    // Renvoie true si la barre doit être sous le jeu. `gameOpen` : il est ouvert et non
    // réduit. `nowMs` : horloge monotone.
    constexpr bool Update(FullscreenFocus focus, bool gameOpen, long long nowMs) noexcept {
        if (focus == FullscreenFocus::Game) {
            if (focus_ != focus) {
                since_ = nowMs;
            }
            focus_ = focus;
            if (nowMs - since_ >= kReturnMs) {
                released_ = false;  // vraiment revenu dans le jeu
            }
            return true;
        }
        if (!gameOpen) {
            released_ = false;
            focus_ = FullscreenFocus::Neutral;
            return false;
        }
        if (focus == FullscreenFocus::StartMenu) {
            released_ = true;
        } else if (focus == FullscreenFocus::Other) {
            if (focus_ != focus) {
                since_ = nowMs;
            }
            released_ = released_ || nowMs - since_ >= kLeaveMs;
        }
        focus_ = focus;
        return !released_;
    }

private:
    bool released_ = false;  // une autre application est passée devant le jeu
    FullscreenFocus focus_ = FullscreenFocus::Neutral;
    long long since_ = 0;  // début de `focus_`
};

// Bande de `height` pixels collée au bord bas de `area`. Sert à la proposition
// envoyée avec ABM_QUERYPOS, puis à recadrer le rectangle que le système a
// ajusté (son bord bas peut remonter, la hauteur doit être rétablie).
constexpr Rect FitBottomBar(const Rect& area, int height) noexcept {
    return {area.left, area.bottom - height, area.right, area.bottom};
}

}  // namespace seventaskbar
