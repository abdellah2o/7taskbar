#pragma once

#include <d2d1_1.h>

#include <string>
#include <vector>

#include "core/calendar.h"
#include "core/panel_layout.h"
#include "render/aero_panel.h"
#include "render/panel_text.h"

namespace seventaskbar {

struct CalendarCellVisual {
    std::wstring text;  // vide : pas de case
    bool outside = false;
};

// Ce que montre la grille : un mois, une année, une décennie ou un siècle.
struct CalendarPage {
    CalendarView view = CalendarView::Month;
    std::wstring title;
    std::vector<std::wstring> weekdays;  // sept noms courts, pour un mois
    std::vector<CalendarCellVisual> cells;
    int selected = -1;
    int today = -1;
};

enum class CalendarMotion {
    None,
    Next,  // la grille glisse vers la gauche
    Previous,
    ZoomOut,  // l'ancienne grille rétrécit dans sa case de la nouvelle
    ZoomIn,
};

struct ClockTime {
    int hour = 0;
    int minute = 0;
    int second = 0;
};

struct CalendarVisual {
    AeroPanelStyle style;
    std::wstring date;
    std::wstring time;
    std::wstring settings;  // lien du bas
    ClockTime clock;
    CalendarPage page;
    bool canGoBack = true;
    bool canGoForward = true;
    CalendarHit hover;
    // Passage d'une page à l'autre, de 0 à 1.
    CalendarMotion motion = CalendarMotion::None;
    CalendarPage previous;
    float progress = 1.0f;
    int zoomCell = 0;  // case agrandie ou rétrécie
};

// Fenêtre de l'horloge façon Windows 7, cadre compris. Tout est dessiné par code.
void PaintCalendarPanel(ID2D1DeviceContext* context, const CalendarVisual& visual,
                        PanelText& text) noexcept;

}  // namespace seventaskbar
