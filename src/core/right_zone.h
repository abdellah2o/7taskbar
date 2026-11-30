#pragma once

#include <algorithm>
#include <vector>

#include "core/geometry.h"

namespace seventaskbar {

enum class ZoneKind { Arrow, TrayIcon, SystemIcon, Clock, ShowDesktop };

struct ZoneItem {
    ZoneKind kind = ZoneKind::Clock;
    int index = 0;  // rang parmi les éléments de même type
    Rect bounds;
};

// Largeurs en pixels.
struct RightZoneMetrics {
    int arrow = 18;
    int icon = 24;
    int gap = 6;          // autour de l'horloge et avant le bouton du bureau
    int showDesktop = 15;
};

struct RightZoneContent {
    bool arrow = true;
    int trayIcons = 0;
    int systemIcons = 0;
    int clockWidth = 0;  // 0 : pas d'horloge
};

struct RightZoneLayout {
    int left = 0;  // limite droite disponible pour les boutons de tâches
    std::vector<ZoneItem> items;  // de gauche à droite
};

// Place la zone de droite, collée au bord droit. De gauche à droite : flèche,
// icônes des applications, indicateurs système, horloge, bureau.
inline RightZoneLayout LayoutRightZone(int width, int height, const RightZoneMetrics& m,
                                       const RightZoneContent& content) {
    RightZoneLayout layout;
    int x = width;
    const auto place = [&](ZoneKind kind, int index, int itemWidth) {
        x -= itemWidth;
        layout.items.push_back({kind, index, {x, 0, x + itemWidth, height}});
    };
    place(ZoneKind::ShowDesktop, 0, m.showDesktop);
    x -= m.gap;
    if (content.clockWidth > 0) {
        place(ZoneKind::Clock, 0, content.clockWidth);
        x -= m.gap;
    }
    for (int i = content.systemIcons - 1; i >= 0; --i) {
        place(ZoneKind::SystemIcon, i, m.icon);
    }
    for (int i = content.trayIcons - 1; i >= 0; --i) {
        place(ZoneKind::TrayIcon, i, m.icon);
    }
    if (content.arrow) {
        place(ZoneKind::Arrow, 0, m.arrow);
    }
    x -= m.gap;
    layout.left = std::max(0, x);
    std::reverse(layout.items.begin(), layout.items.end());
    return layout;
}

}  // namespace seventaskbar
