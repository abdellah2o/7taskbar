#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/calendar.h"
#include "core/geometry.h"

namespace seventaskbar {

// Fenêtres du volume et du calendrier de Windows 7. Toutes les positions sont en
// unités, depuis le coin haut gauche du cadre, mesurées à 100 % (docs/volets.md).
inline constexpr int kPanelFrameDip = 8;   // cadre de verre, filets compris
inline constexpr int kPanelStripDip = 43;  // bande du bas, dans le panneau blanc
inline constexpr int kPanelGapDip = 8;     // jusqu'à la barre et au bord de l'écran
inline constexpr int kPanelShadowDip = 20;  // place de l'ombre autour du cadre

inline constexpr Size kVolumePanelDip{84, 305};
inline constexpr Size kCalendarPanelDip{345, 263};

constexpr bool Contains(const Rect& r, double x, double y) noexcept {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

// Coin haut gauche du cadre (pixels) : centré sur l'élément cliqué, juste au-dessus de
// la barre, sans sortir de l'écran.
constexpr Rect PlacePanel(const Rect& anchor, int barTop, const Rect& screen, const Size& dip,
                          int dpi) noexcept {
    const int width = ScaleDip(dip.width, dpi);
    const int height = ScaleDip(dip.height, dpi);
    const int gap = ScaleDip(kPanelGapDip, dpi);
    const int first = screen.left + gap;
    const int last = std::max(first, screen.right - gap - width);
    const int left = std::clamp((anchor.left + anchor.right - width) / 2, first, last);
    const int top = std::max(screen.top, barTop - gap - height);
    return {left, top, left + width, top + height};
}

// --- Volume ---

enum class VolumePart { None, Device, Slider, Mute, Mixer };

inline constexpr Rect kVolumeDeviceDip{22, 20, 61, 56};
inline constexpr Rect kVolumeMuteDip{26, 206, 58, 236};
inline constexpr Rect kVolumeSliderDip{26, 70, 58, 200};
inline constexpr Rect kVolumeMixerDip{8, 254, 76, 297};
// Milieu du curseur au volume 100 et au volume 0.
inline constexpr double kVolumeTopDip = 77.5;
inline constexpr double kVolumeBottomDip = 191.0;
inline constexpr double kVolumeThumbHalfDip = 5.0;
// La souris est sur le curseur jusqu'à cette distance de son milieu (relevée au pixel).
inline constexpr double kVolumeThumbReachDip = kVolumeThumbHalfDip + 1.0;

constexpr double VolumeY(double volume) noexcept {
    return kVolumeBottomDip -
           std::clamp(volume, 0.0, 100.0) / 100.0 * (kVolumeBottomDip - kVolumeTopDip);
}

constexpr int VolumeAt(double y) noexcept {
    const double volume = (kVolumeBottomDip - y) / (kVolumeBottomDip - kVolumeTopDip) * 100.0;
    return static_cast<int>(std::clamp(volume, 0.0, 100.0) + 0.5);
}

constexpr bool OnVolumeThumb(double x, double y, double volume) noexcept {
    const double middle = VolumeY(volume);
    return x >= 28 && x < 48 && y >= middle - kVolumeThumbReachDip &&
           y < middle + kVolumeThumbReachDip;
}

constexpr VolumePart VolumePartAt(double x, double y) noexcept {
    return Contains(kVolumeDeviceDip, x, y)   ? VolumePart::Device
           : Contains(kVolumeSliderDip, x, y) ? VolumePart::Slider
           : Contains(kVolumeMuteDip, x, y)   ? VolumePart::Mute
           : Contains(kVolumeMixerDip, x, y)  ? VolumePart::Mixer
                                              : VolumePart::None;
}

// Clavier et molette, comme Windows 7 : 1 par flèche, 2 par cran, 20 par page.
inline constexpr int kVolumeLine = 1;
inline constexpr int kVolumeWheel = 2;
inline constexpr int kVolumePage = 20;

// Volume voulu par la touche `key` (code virtuel de Windows), sans borne ; nullopt si ce
// n'est pas une touche de réglage.
constexpr std::optional<int> VolumeAfterKey(unsigned key, int volume) noexcept {
    switch (key) {
        case 0x26:  // flèche haut
        case 0x27:  // flèche droite
            return volume + kVolumeLine;
        case 0x28:  // flèche bas
        case 0x25:  // flèche gauche
            return volume - kVolumeLine;
        case 0x21:  // page précédente
            return volume + kVolumePage;
        case 0x22:  // page suivante
            return volume - kVolumePage;
        case 0x24:  // début
            return 100;
        case 0x23:  // fin
            return 0;
        default:
            return std::nullopt;
    }
}

// Clic maintenu sur la glissière, à la hauteur `y` : sens qui rapproche le curseur de la
// souris (1 : plus fort, -1 : moins fort), 0 si elle est déjà dessus.
constexpr int VolumePageWay(double y, int volume) noexcept {
    const double middle = VolumeY(volume);
    return y < middle - kVolumeThumbReachDip    ? 1
           : y >= middle + kVolumeThumbReachDip ? -1
                                                : 0;
}

// Volume après une page de ce clic. Relevé sous Windows 7 : le sens `way`, pris à l'appui,
// ne change plus. Le curseur peut donc dépasser la souris, mais ne revient pas en arrière.
constexpr int VolumeAfterPage(double y, int volume, int way) noexcept {
    return way != 0 && VolumePageWay(y, volume) == way
               ? std::clamp(volume + way * kVolumePage, 0, 100)
               : volume;
}

// Ce que fait un caractère tapé dans la fenêtre du volume, relevé sous Windows 7.
enum class VolumeTyping { Nothing, Sample, Mixer };

constexpr VolumeTyping VolumeAfterCharacter(wchar_t character) noexcept {
    switch (character) {
        case L'm':  // « Mélangeur »
        case L'M':
            return VolumeTyping::Mixer;
        case L'v':  // muette, sans effet visible
        case L'V':
        case L' ':
        case L'\t':
        case L'\n':
        case L'\r':
        case 0x1B:  // Échap
            return VolumeTyping::Nothing;
        default:
            return VolumeTyping::Sample;
    }
}

// --- Calendrier ---

enum class CalendarPart { None, Date, Back, Title, Forward, Cell, Settings };

struct CalendarHit {
    CalendarPart part = CalendarPart::None;
    int cell = -1;

    friend constexpr bool operator==(const CalendarHit&, const CalendarHit&) = default;
};

inline constexpr Rect kCalendarDateDip{100, 20, 243, 38};
inline constexpr Rect kCalendarBackDip{22, 57, 38, 74};
inline constexpr Rect kCalendarForwardDip{168, 57, 184, 74};
inline constexpr Rect kCalendarTitleDip{42, 57, 164, 74};
inline constexpr Rect kCalendarSettingsDip{40, 222, 304, 244};
// La grille : sept colonnes de 23 sur 15 pour les jours, quatre de 40 sur 35 sinon.
inline constexpr Rect kCalendarGridDip{22, 81, 183, 187};
inline constexpr int kCalendarDaysTopDip = 97;

constexpr Rect CalendarCellDip(CalendarView view, int index) noexcept {
    if (view == CalendarView::Month) {
        const int left = kCalendarGridDip.left + 23 * (index % 7);
        const int top = kCalendarDaysTopDip + 15 * (index / 7);
        return {left, top, left + 23, top + 15};
    }
    const int left = kCalendarGridDip.left + 40 * (index % 4);
    const int top = kCalendarGridDip.top + 35 * (index / 4);
    return {left, top, left + 40, top + 35};
}

constexpr CalendarHit CalendarPartAt(CalendarView view, double x, double y) noexcept {
    if (Contains(kCalendarDateDip, x, y)) {
        return {CalendarPart::Date};
    }
    if (Contains(kCalendarBackDip, x, y)) {
        return {CalendarPart::Back};
    }
    if (Contains(kCalendarForwardDip, x, y)) {
        return {CalendarPart::Forward};
    }
    if (Contains(kCalendarTitleDip, x, y)) {
        return {CalendarPart::Title};
    }
    if (Contains(kCalendarSettingsDip, x, y)) {
        return {CalendarPart::Settings};
    }
    const int count = view == CalendarView::Month ? 42 : 12;
    for (int i = 0; i < count; ++i) {
        if (Contains(CalendarCellDip(view, i), x, y)) {
            return {CalendarPart::Cell, i};
        }
    }
    return {};
}

}  // namespace seventaskbar
