#include "ui/calendar_window.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

#include "app_ids.h"
#include "shell/system_tools.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kClockTimerId = 1;
constexpr UINT_PTR kMotionTimerId = 2;
constexpr UINT_PTR kRepeatTimerId = 3;
constexpr UINT kFrameMs = 10;
// Relevé sous Windows 7 : glissement de 250 à 280 ms, zoom d'environ 200 ms.
constexpr float kSlideMs = 260.0f;
constexpr float kZoomMs = 200.0f;
// Flèche maintenue enfoncée.
constexpr UINT kRepeatDelayMs = 500;
constexpr UINT kRepeatMs = 280;

std::wstring LocaleText(LCTYPE type) {
    wchar_t text[80] = {};
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, text, static_cast<int>(std::size(text)));
    return text;
}

std::wstring FormatDate(const SYSTEMTIME& date, DWORD flags) {
    wchar_t text[128] = {};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, flags, &date, nullptr, text,
                    static_cast<int>(std::size(text)), nullptr);
    return text;
}

float MotionMs(CalendarMotion motion) noexcept {
    return motion == CalendarMotion::Next || motion == CalendarMotion::Previous ? kSlideMs
                                                                                 : kZoomMs;
}

}  // namespace

const wchar_t* CalendarWindow::ClassName() const noexcept { return kCalendarWindowClass; }

bool CalendarWindow::OnOpen() noexcept {
    try {
        for (std::size_t i = 0; i < weekdays_.size(); ++i) {
            weekdays_[i] = LocaleText(LOCALE_SSHORTESTDAYNAME1 + static_cast<LCTYPE>(i));
        }
        // Les constantes des douze mois se suivent.
        for (std::size_t i = 0; i < months_.size(); ++i) {
            months_[i] = LocaleText(LOCALE_SABBREVMONTHNAME1 + static_cast<LCTYPE>(i));
        }
        const std::wstring first = LocaleText(LOCALE_IFIRSTDAYOFWEEK);  // « 0 » : lundi
        Tick();
        model_ = CalendarModel(today_, first.empty() ? 0 : first[0] - L'0');
    } catch (...) {
        return false;
    }
    hover_ = pressed_ = {};
    motion_ = CalendarMotion::None;
    wheel_ = 0;
    return true;
}

void CalendarWindow::OnClose() noexcept {
    KillTimer(window(), kClockTimerId);
    KillTimer(window(), kMotionTimerId);
    KillTimer(window(), kRepeatTimerId);
}

void CalendarWindow::Tick() noexcept {
    GetLocalTime(&now_);
    today_ = {now_.wYear, now_.wMonth, now_.wDay};
    try {
        wchar_t text[64] = {};
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now_, nullptr, text,
                        static_cast<int>(std::size(text)));
        time_ = text;
        date_ = FormatDate(now_, DATE_LONGDATE);
    } catch (...) {
    }
    // Quelques millisecondes après le changement de seconde, pour ne pas l'annoncer trop tôt.
    SetTimer(window(), kClockTimerId, 1005u - now_.wMilliseconds, nullptr);
}

CalendarPage CalendarWindow::Page() const {
    CalendarPage page;
    page.view = model_.view();
    const CalendarDate& selected = model_.selected();
    const std::vector<CalendarCell> cells = model_.Cells();
    switch (page.view) {
        case CalendarView::Month: {
            SYSTEMTIME month{};
            month.wYear = static_cast<WORD>(selected.year);
            month.wMonth = static_cast<WORD>(selected.month);
            month.wDay = 1;
            page.title = FormatDate(month, DATE_YEARMONTH);
            for (int i = 0; i < 7; ++i) {
                page.weekdays.push_back(
                    weekdays_[static_cast<std::size_t>((model_.firstWeekday() + i) % 7)]);
            }
            break;
        }
        case CalendarView::Year:
            page.title = std::to_wstring(selected.year);
            break;
        case CalendarView::Decade:
        case CalendarView::Century:
            page.title = std::to_wstring(model_.Origin()) + L"-" +
                         std::to_wstring(model_.Origin() +
                                         (page.view == CalendarView::Decade ? 9 : 99));
            break;
    }
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const CalendarCell& cell = cells[i];
        CalendarCellVisual visual;
        visual.outside = cell.outside;
        if (cell.valid) {
            switch (page.view) {
                case CalendarView::Month:
                    visual.text = std::to_wstring(cell.date.day);
                    if (cell.date == today_) {
                        page.today = static_cast<int>(i);
                    }
                    break;
                case CalendarView::Year:
                    visual.text = months_[static_cast<std::size_t>(cell.date.month - 1)];
                    break;
                case CalendarView::Decade:
                    visual.text = std::to_wstring(cell.date.year);
                    break;
                case CalendarView::Century:
                    visual.text = std::to_wstring(cell.date.year) + L"-\n" +
                                  std::to_wstring(cell.date.year + 9);
                    break;
            }
        }
        page.cells.push_back(std::move(visual));
    }
    page.selected = model_.SelectedCell();
    return page;
}

void CalendarWindow::Paint(ID2D1DeviceContext* context, const AeroPanelStyle& style,
                           PanelText& text) {
    CalendarVisual visual;
    visual.style = style;
    visual.date = date_;
    visual.time = time_;
    visual.settings = L"Modifier les paramètres de la date et de l’heure...";
    visual.clock = {now_.wHour, now_.wMinute, now_.wSecond};
    visual.page = Page();
    visual.canGoBack = model_.Neighbor(-1).has_value();
    visual.canGoForward = model_.Neighbor(1).has_value();
    visual.hover = hover_;
    if (motion_ != CalendarMotion::None) {
        visual.motion = motion_;
        visual.previous = previous_;
        visual.progress =
            static_cast<float>(GetTickCount64() - motionAt_) / MotionMs(motion_);
        visual.zoomCell = zoomCell_;
    }
    PaintCalendarPanel(context, visual, text);
}

template <typename Change>
void CalendarWindow::Animate(CalendarMotion motion, const Change& change) noexcept {
    try {
        CalendarPage before = Page();
        if (!change()) {
            return;
        }
        previous_ = std::move(before);
    } catch (...) {
        return;
    }
    motion_ = motion;
    motionAt_ = GetTickCount64();
    SetTimer(window(), kMotionTimerId, kFrameMs, nullptr);
    Redraw();
}

void CalendarWindow::Turn(int direction) noexcept {
    Animate(direction > 0 ? CalendarMotion::Next : CalendarMotion::Previous,
            [&] { return model_.Turn(direction); });
}

void CalendarWindow::ZoomOut() noexcept {
    Animate(CalendarMotion::ZoomOut, [&] {
        const bool changed = model_.ZoomOut();
        zoomCell_ = model_.SelectedCell();
        return changed;
    });
}

void CalendarWindow::Choose(int cell) noexcept {
    if (model_.view() != CalendarView::Month) {
        zoomCell_ = cell;
        Animate(CalendarMotion::ZoomIn, [&] { return model_.Choose(cell); });
        return;
    }
    // Un jour d'un mois voisin y emmène.
    CalendarModel next = model_;
    try {
        if (!next.Choose(cell)) {
            return;
        }
    } catch (...) {
        return;
    }
    const CalendarDate& to = next.selected();
    const CalendarDate& from = model_.selected();
    if (to.month == from.month && to.year == from.year) {
        model_ = next;
        Redraw();
        return;
    }
    Animate(to > from ? CalendarMotion::Next : CalendarMotion::Previous, [&] {
        model_ = next;
        return true;
    });
}

void CalendarWindow::Press(double x, double y) noexcept {
    pressed_ = hover_ = CalendarPartAt(model_.view(), x, y);
    if (pressed_.part == CalendarPart::None) {
        return;
    }
    SetCapture(window());
    switch (pressed_.part) {
        case CalendarPart::Back:
        case CalendarPart::Forward:
            Turn(pressed_.part == CalendarPart::Forward ? 1 : -1);
            SetTimer(window(), kRepeatTimerId, kRepeatDelayMs, nullptr);
            break;
        case CalendarPart::Title:
            ZoomOut();
            break;
        case CalendarPart::Cell:
            Choose(pressed_.cell);
            break;
        default:
            break;  // liens : au relâchement
    }
}

void CalendarWindow::Release(double x, double y) noexcept {
    const CalendarPart pressed = std::exchange(pressed_, {}).part;
    KillTimer(window(), kRepeatTimerId);
    if (GetCapture() == window()) {
        ReleaseCapture();
    }
    hover_ = CalendarPartAt(model_.view(), x, y);
    if (pressed == CalendarPart::Date && hover_.part == pressed) {
        model_.GoTo(today_);
        motion_ = CalendarMotion::None;
    } else if (pressed == CalendarPart::Settings && hover_.part == pressed) {
        Hide();
        OpenControlPanel(L"timedate.cpl");
        return;
    }
    Redraw();
}

void CalendarWindow::OnMouse(UINT message, double x, double y) noexcept {
    switch (message) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            Press(x, y);
            break;
        case WM_LBUTTONUP:
            Release(x, y);
            break;
        default: {
            const CalendarHit hit = CalendarPartAt(model_.view(), x, y);
            if (hit != hover_) {
                hover_ = hit;
                Redraw();
            }
            break;
        }
    }
}

void CalendarWindow::OnMouseLeave() noexcept {
    if (hover_ != CalendarHit{}) {
        hover_ = {};
        Redraw();
    }
}

void CalendarWindow::OnKey(WPARAM key) noexcept {
    // Un changement de mois glisse, un déplacement dans la page est immédiat.
    CalendarModel next = model_;
    const CalendarDate from = model_.selected();
    switch (key) {
        case VK_LEFT:
            next.Move(-1, 0);
            break;
        case VK_RIGHT:
            next.Move(1, 0);
            break;
        case VK_UP:
            next.Move(0, -1);
            break;
        case VK_DOWN:
            next.Move(0, 1);
            break;
        case VK_PRIOR:
            next.TurnKeepingDay(-1);
            break;
        case VK_NEXT:
            next.TurnKeepingDay(1);
            break;
        case VK_HOME:
            next.Select({from.year, from.month, 1});
            break;
        case VK_END:
            next.Select({from.year, from.month, DaysInMonth(from.year, from.month)});
            break;
        case VK_RETURN:
            if (model_.view() != CalendarView::Month) {
                try {
                    Choose(model_.SelectedCell());
                } catch (...) {
                }
            }
            return;
        default:
            return;
    }
    const CalendarDate to = next.selected();
    if (to == from) {
        return;
    }
    bool same = false;
    switch (model_.view()) {
        case CalendarView::Month:
            same = to.year == from.year && to.month == from.month;
            break;
        case CalendarView::Year:
            same = to.year == from.year;
            break;
        default:
            same = next.Origin() == model_.Origin();
            break;
    }
    if (same) {
        model_ = next;
        Redraw();
        return;
    }
    Animate(to > from ? CalendarMotion::Next : CalendarMotion::Previous, [&] {
        model_ = next;
        return true;
    });
}

void CalendarWindow::OnWheel(int delta, bool) noexcept {
    wheel_ += delta;
    const int notches = wheel_ / WHEEL_DELTA;
    wheel_ -= notches * WHEEL_DELTA;
    if (notches != 0) {
        Turn(notches > 0 ? -1 : 1);
    }
}

void CalendarWindow::OnTimer(UINT_PTR id) noexcept {
    switch (id) {
        case kClockTimerId:
            Tick();
            Redraw();
            break;
        case kMotionTimerId:
            if (static_cast<float>(GetTickCount64() - motionAt_) >= MotionMs(motion_)) {
                motion_ = CalendarMotion::None;
                KillTimer(window(), kMotionTimerId);
            }
            Redraw();
            break;
        case kRepeatTimerId:
            SetTimer(window(), kRepeatTimerId, kRepeatMs, nullptr);
            if (hover_ == pressed_) {
                Turn(pressed_.part == CalendarPart::Forward ? 1 : -1);
            }
            break;
        default:
            break;
    }
}

}  // namespace seventaskbar
