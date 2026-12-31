#pragma once

#include <array>
#include <string>

#include "core/calendar.h"
#include "render/calendar_paint.h"
#include "ui/panel_window.h"

namespace seventaskbar {

// Fenêtre de l'horloge façon Windows 7 : date, calendrier et cadran.
class CalendarWindow final : public PanelWindow {
protected:
    const wchar_t* ClassName() const noexcept override;
    Size DipSize() const noexcept override { return kCalendarPanelDip; }
    bool OnOpen() noexcept override;
    void OnClose() noexcept override;
    void Paint(ID2D1DeviceContext* context, const AeroPanelStyle& style,
               PanelText& text) override;
    void OnMouse(UINT message, double x, double y) noexcept override;
    void OnMouseLeave() noexcept override;
    void OnKey(WPARAM key) noexcept override;
    void OnWheel(int delta, bool modified) noexcept override;
    void OnTimer(UINT_PTR id) noexcept override;
    bool OverLink() const noexcept override {
        return hover_.part == CalendarPart::Date || hover_.part == CalendarPart::Settings;
    }

private:
    // Relit l'heure ; la prochaine fois, au changement de seconde.
    void Tick() noexcept;
    CalendarPage Page() const;
    // Exécute `change` sur le calendrier et anime le passage d'une page à l'autre.
    template <typename Change>
    void Animate(CalendarMotion motion, const Change& change) noexcept;
    void Turn(int direction) noexcept;
    void ZoomOut() noexcept;
    void Choose(int cell) noexcept;
    void Press(double x, double y) noexcept;
    void Release(double x, double y) noexcept;

    CalendarModel model_{{2000, 1, 1}, 0};
    CalendarDate today_;
    SYSTEMTIME now_{};
    std::wstring date_;
    std::wstring time_;
    std::array<std::wstring, 7> weekdays_;  // lundi en premier
    std::array<std::wstring, 12> months_;
    CalendarHit hover_;
    CalendarHit pressed_;
    CalendarMotion motion_ = CalendarMotion::None;
    CalendarPage previous_;
    ULONGLONG motionAt_ = 0;
    int zoomCell_ = 0;
    int wheel_ = 0;
};

}  // namespace seventaskbar
