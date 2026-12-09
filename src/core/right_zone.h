#pragma once

#include <algorithm>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

enum class ZoneKind { Arrow, TrayIcon, SystemIcon, Clock, ShowDesktop, Language };

struct ZoneItem {
    ZoneKind kind = ZoneKind::Clock;
    int index = 0;  // rang parmi les éléments de même type
    Rect bounds;
};

// Largeurs en pixels ; les valeurs par défaut sont en unités indépendantes du
// DPI, mesurées sur la barre de Windows 7 à 100 % : cases de 24 pour la flèche
// et les icônes, 4 avant l'horloge, horloge collée au bouton du bureau (15).
struct RightZoneMetrics {
    int arrow = 24;
    int icon = 24;
    int gap = 6;          // entre les boutons de tâches et la flèche
    int showDesktop = 15;
    int clockGap = 4;     // entre la dernière icône et l'horloge
    int desktopGap = 0;   // entre l'horloge et le bouton du bureau
    int languageGap = 6;  // entre le bouton de langue et la flèche
};

// Marge totale autour du texte de l'horloge, comptée sur la largeur mesurée par
// DirectWrite : sous Windows 7, la case de « 09/12/2026 » fait 79 unités.
inline constexpr int kClockPaddingDip = 17;
// Bouton de langue : largeur du texte plus cette marge (Windows 7 : 20 pour
// « FR »), 24 de haut, à 6 du haut de la barre.
inline constexpr int kLanguagePaddingDip = 6;
inline constexpr int kLanguageHeightDip = 24;
inline constexpr int kLanguageTopDip = 6;

struct RightZoneContent {
    bool arrow = true;
    int trayIcons = 0;
    int systemIcons = 0;
    int clockWidth = 0;  // 0 : pas d'horloge
    int languageWidth = 0;  // largeur du bouton de langue, 0 : pas de bouton
};

struct RightZoneLayout {
    int left = 0;  // limite droite disponible pour les boutons de tâches
    std::vector<ZoneItem> items;  // de gauche à droite
};

// Place la zone de droite, collée au bord droit. De gauche à droite : bouton de
// langue, flèche, icônes des applications, indicateurs système, horloge, bureau.
inline RightZoneLayout LayoutRightZone(int width, int height, const RightZoneMetrics& m,
                                       const RightZoneContent& content) {
    RightZoneLayout layout;
    int x = width;
    const auto place = [&](ZoneKind kind, int index, int itemWidth) {
        x -= itemWidth;
        layout.items.push_back({kind, index, {x, 0, x + itemWidth, height}});
    };
    place(ZoneKind::ShowDesktop, 0, m.showDesktop);
    if (content.clockWidth > 0) {
        x -= m.desktopGap;
        place(ZoneKind::Clock, 0, content.clockWidth);
    }
    x -= m.clockGap;
    for (int i = content.systemIcons - 1; i >= 0; --i) {
        place(ZoneKind::SystemIcon, i, m.icon);
    }
    for (int i = content.trayIcons - 1; i >= 0; --i) {
        place(ZoneKind::TrayIcon, i, m.icon);
    }
    if (content.arrow) {
        place(ZoneKind::Arrow, 0, m.arrow);
    }
    // Le bouton de langue, à gauche de la flèche ; l'élément comprend l'écart
    // qui l'en sépare, le bouton est dessiné dans sa partie gauche.
    if (content.languageWidth > 0) {
        place(ZoneKind::Language, 0, content.languageWidth + m.languageGap);
    }
    x -= m.gap;
    layout.left = std::max(0, x);
    std::reverse(layout.items.begin(), layout.items.end());
    return layout;
}

}  // namespace seventaskbar
