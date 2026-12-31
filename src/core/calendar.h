#pragma once

#include <algorithm>
#include <compare>
#include <optional>
#include <vector>

namespace seventaskbar {

// Dates du calendrier grégorien et navigation du calendrier de l'horloge, relevées
// sur celui de Windows 7 (docs/volets.md).
struct CalendarDate {
    int year = 1900;
    int month = 1;  // 1 à 12
    int day = 1;

    friend constexpr auto operator<=>(const CalendarDate&, const CalendarDate&) = default;
};

inline constexpr CalendarDate kFirstCalendarDate{1900, 1, 1};
inline constexpr CalendarDate kLastCalendarDate{2099, 12, 31};

constexpr int DaysInMonth(int year, int month) noexcept {
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 2                                              ? (leap ? 29 : 28)
           : month == 4 || month == 6 || month == 9 || month == 11 ? 30
                                                                   : 31;
}

// Numéro de jour, continu d'un mois à l'autre (0 : 1er mars de l'an 0).
constexpr int DayNumber(const CalendarDate& date) noexcept {
    const int year = date.month > 2 ? date.year : date.year - 1;
    const int month = (date.month + 9) % 12;  // mars = 0
    return 365 * year + year / 4 - year / 100 + year / 400 + (month * 306 + 5) / 10 + date.day -
           1;
}

constexpr CalendarDate DateFromDayNumber(int number) noexcept {
    int year = static_cast<int>((10000LL * number + 14780) / 3652425);
    int rest = number - (365 * year + year / 4 - year / 100 + year / 400);
    if (rest < 0) {
        --year;
        rest = number - (365 * year + year / 4 - year / 100 + year / 400);
    }
    const int month = (100 * rest + 52) / 3060;
    return {year + (month + 2) / 12, (month + 2) % 12 + 1, rest - (month * 306 + 5) / 10 + 1};
}

// 0 : lundi, 6 : dimanche.
constexpr int WeekdayOf(const CalendarDate& date) noexcept { return (DayNumber(date) + 2) % 7; }

constexpr CalendarDate ClampDay(int year, int month, int day) noexcept {
    return {year, month, std::clamp(day, 1, DaysInMonth(year, month))};
}

enum class CalendarView { Month, Year, Decade, Century };

struct CalendarCell {
    CalendarDate date;     // le jour, ou le premier de la période
    bool outside = false;  // hors de la période affichée : en gris
    bool valid = true;     // hors des limites du calendrier : case vide
};

// Une date choisie et l'échelle à laquelle on la regarde : la période affichée est
// toujours celle qui contient la date.
class CalendarModel {
public:
    // `firstWeekday` : premier jour de la semaine, 0 pour lundi.
    constexpr CalendarModel(const CalendarDate& today, int firstWeekday) noexcept
        : selected_(today), firstWeekday_(((firstWeekday % 7) + 7) % 7) {}

    constexpr CalendarView view() const noexcept { return view_; }
    constexpr const CalendarDate& selected() const noexcept { return selected_; }
    constexpr int firstWeekday() const noexcept { return firstWeekday_; }

    // 42 jours, ou 12 mois, années ou décennies.
    std::vector<CalendarCell> Cells() const {
        std::vector<CalendarCell> cells;
        if (view_ == CalendarView::Month) {
            // Un mois qui commence le premier jour de la semaine garde au-dessus une
            // semaine entière du mois précédent.
            const CalendarDate first{selected_.year, selected_.month, 1};
            const int lead = (WeekdayOf(first) - firstWeekday_ + 7) % 7;
            const int start = DayNumber(first) - (lead == 0 ? 7 : lead);
            for (int i = 0; i < 42; ++i) {
                const CalendarDate date = DateFromDayNumber(start + i);
                cells.push_back({date, date.month != selected_.month, InRange(date)});
            }
            return cells;
        }
        const int step = Step();
        // Années et décennies débordent d'une case de chaque côté.
        const int start = view_ == CalendarView::Year ? 0 : Origin() - step;
        for (int i = 0; i < 12; ++i) {
            if (view_ == CalendarView::Year) {
                cells.push_back({{selected_.year, i + 1, 1}, false, true});
                continue;
            }
            const CalendarDate date{start + i * step, 1, 1};
            cells.push_back({date, i == 0 || i == 11,
                             date.year >= kFirstCalendarDate.year &&
                                 date.year <= kLastCalendarDate.year});
        }
        return cells;
    }

    // Case qui contient la date choisie.
    int SelectedCell() const {
        switch (view_) {
            case CalendarView::Month:
                return DayNumber(selected_) - DayNumber(Cells().front().date);
            case CalendarView::Year:
                return selected_.month - 1;
            default:
                return (selected_.year - Origin()) / Step() + 1;
        }
    }

    // Première année de la décennie ou du siècle affiché.
    constexpr int Origin() const noexcept {
        const int span = view_ == CalendarView::Century ? 100 : 10;
        return selected_.year / span * span;
    }

    // Flèches : période voisine (`direction` : -1 ou 1), vide hors limites.
    constexpr std::optional<CalendarDate> Neighbor(int direction) const noexcept {
        CalendarDate date = selected_;
        switch (view_) {
            case CalendarView::Month: {
                const int month = selected_.year * 12 + selected_.month - 1 + direction;
                date = {month / 12, month % 12 + 1, 1};
                break;
            }
            case CalendarView::Year:
                date = ClampDay(selected_.year + direction, 1, selected_.day);
                break;
            case CalendarView::Decade:
                date = ClampDay(Origin() + 10 * direction, selected_.month, selected_.day);
                break;
            case CalendarView::Century:
                date = ClampDay(Origin() + 100 * direction, selected_.month, selected_.day);
                break;
        }
        return InRange(date) ? std::optional(date) : std::nullopt;
    }

    constexpr bool Turn(int direction) noexcept {
        const std::optional<CalendarDate> date = Neighbor(direction);
        if (date) {
            selected_ = *date;
        }
        return date.has_value();
    }

    // Clic sur le titre : période plus grande.
    constexpr bool ZoomOut() noexcept {
        if (view_ == CalendarView::Century) {
            return false;
        }
        view_ = static_cast<CalendarView>(static_cast<int>(view_) + 1);
        return true;
    }

    // Clic sur une case : choisit le jour, ou entre dans la période.
    bool Choose(int index) {
        const std::vector<CalendarCell> cells = Cells();
        if (index < 0 || index >= static_cast<int>(cells.size()) ||
            !cells[static_cast<std::size_t>(index)].valid) {
            return false;
        }
        const CalendarDate& date = cells[static_cast<std::size_t>(index)].date;
        switch (view_) {
            case CalendarView::Month:
                selected_ = date;
                return true;
            case CalendarView::Year:
                selected_ = ClampDay(date.year, date.month, selected_.day);
                break;
            case CalendarView::Decade:
                selected_ = ClampDay(date.year, selected_.month, selected_.day);
                break;
            case CalendarView::Century:
                selected_ = ClampDay(date.year + selected_.year % 10, selected_.month,
                                     selected_.day);
                break;
        }
        view_ = static_cast<CalendarView>(static_cast<int>(view_) - 1);
        return true;
    }

    // Flèches du clavier : `columns` et `rows` cases plus loin.
    constexpr bool Move(int columns, int rows) noexcept {
        CalendarDate date = selected_;
        switch (view_) {
            case CalendarView::Month:
                date = DateFromDayNumber(DayNumber(selected_) + columns + 7 * rows);
                break;
            case CalendarView::Year: {
                const int month = selected_.year * 12 + selected_.month - 1 + columns + 4 * rows;
                date = ClampDay(month / 12, month % 12 + 1, selected_.day);
                break;
            }
            default:
                date = ClampDay(selected_.year + Step() * (columns + 4 * rows), selected_.month,
                                selected_.day);
                break;
        }
        return Select(date);
    }

    // Page précédente ou suivante : le même jour, un mois plus loin.
    constexpr bool TurnKeepingDay(int direction) noexcept {
        if (view_ != CalendarView::Month) {
            return Turn(direction);
        }
        const int month = selected_.year * 12 + selected_.month - 1 + direction;
        return Select(ClampDay(month / 12, month % 12 + 1, selected_.day));
    }

    constexpr bool Select(const CalendarDate& date) noexcept {
        if (!InRange(date) || date == selected_) {
            return false;
        }
        selected_ = date;
        return true;
    }

    constexpr void GoTo(const CalendarDate& date) noexcept {
        view_ = CalendarView::Month;
        selected_ = date;
    }

private:
    static constexpr bool InRange(const CalendarDate& date) noexcept {
        return date >= kFirstCalendarDate && date <= kLastCalendarDate;
    }
    // Années par case.
    constexpr int Step() const noexcept { return view_ == CalendarView::Century ? 10 : 1; }

    CalendarDate selected_;
    CalendarView view_ = CalendarView::Month;
    int firstWeekday_;
};

}  // namespace seventaskbar
