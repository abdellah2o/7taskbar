#pragma once

#include <d2d1_1.h>

#include <string>
#include <vector>

#include "core/right_zone.h"
#include "render/flyout_paint.h"
#include "shell/icons.h"
#include "shell/system_info.h"

namespace seventaskbar {

enum class SystemIconKind { Network, Volume, Battery };

struct ZoneItemVisual {
    ZoneItem item;
    bool hover = false;
    bool pressed = false;
    IconPtr icon;  // icône d'application hébergée
    SystemIconKind system = SystemIconKind::Network;
};

struct NotificationVisual {
    std::vector<ZoneItemVisual> items;
    std::wstring time;
    std::wstring date;
    std::wstring language;  // abréviation du bouton de langue (« FR »)
    SystemStatus status;
    int connectingBars = 0;  // barres allumées pendant une connexion Wi-Fi
};

// Largeur du bouton de langue pour ce texte, en pixels.
int LanguageButtonWidth(GlowText& text, const std::wstring& language, int dpi) noexcept;

// Largeur nécessaire aux deux lignes de l'horloge, en pixels.
float MeasureClock(GlowText& text, const std::wstring& time, const std::wstring& date,
                   int dpi) noexcept;

// Tout sauf les icônes d'applications, dont le rendu gère les bitmaps. Les
// indicateurs sont des dessins originaux.
void PaintNotificationArea(ID2D1DeviceContext* context, const NotificationVisual& visual,
                           int dpi, GlowText& text) noexcept;

}  // namespace seventaskbar
