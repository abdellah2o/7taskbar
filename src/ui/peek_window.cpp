#include "ui/peek_window.h"

#include <dwmapi.h>

#include <algorithm>

#include "app_ids.h"
#include "render/metrics.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kFadeTimerId = 1;
// Mesuré sous Windows 7 : environ 200 ms, à l'apparition comme à la disparition.
constexpr float kFadeMs = 200.0f;

struct Placement {
    RECT bounds{};  // contour visible de la fenêtre, en coordonnées d'écran
    bool valid = false;
};

// Emplacement qu'occupe (ou occuperait, si elle est réduite) une fenêtre.
Placement VisiblePlacement(HWND window) noexcept {
    Placement result;
    if (!IsIconic(window)) {
        result.valid = SUCCEEDED(DwmGetWindowAttribute(
            window, DWMWA_EXTENDED_FRAME_BOUNDS, &result.bounds, sizeof(result.bounds)));
        return result;
    }
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetWindowPlacement(window, &placement) ||
        !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
        return result;
    }
    if (placement.flags & WPF_RESTORETOMAXIMIZED) {
        result.bounds = monitor.rcWork;
    } else {
        result.bounds = placement.rcNormalPosition;  // coordonnées de zone de travail
        OffsetRect(&result.bounds, monitor.rcWork.left - monitor.rcMonitor.left,
                   monitor.rcWork.top - monitor.rcMonitor.top);
    }
    result.valid = true;
    return result;
}

// Rang d'une fenêtre dans l'ordre d'empilement (0 : tout devant). Une fenêtre
// introuvable passe derrière les autres.
int ZOrderRank(HWND window) noexcept {
    int rank = 0;
    for (HWND w = GetTopWindow(nullptr); w && rank < 4096; w = GetWindow(w, GW_HWNDNEXT)) {
        if (w == window) {
            return rank;
        }
        ++rank;
    }
    return 4096;
}

}  // namespace

PeekWindow::~PeekWindow() {
    desktop_.Reset();
    target_.Reset();
    if (overlay_) {
        DestroyWindow(overlay_);
    }
    if (backdrop_) {
        DestroyWindow(backdrop_);
    }
}

HWND PeekWindow::CreateLayer(HINSTANCE instance) noexcept {
    const HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP,
        kPeekWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (window) {
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        // Pas d'animation du système à l'apparition.
        const BOOL disabled = TRUE;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled,
                              sizeof(disabled));
    }
    return window;
}

bool PeekWindow::Create(HINSTANCE instance) noexcept {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &PeekWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kPeekWindowClass;
    RegisterClassExW(&windowClass);
    backdrop_ = CreateLayer(instance);
    overlay_ = CreateLayer(instance);
    return backdrop_ && overlay_;
}

void PeekWindow::Show(HWND target, const std::vector<HWND>& others, HWND below) noexcept {
    if (!backdrop_ || !overlay_ || (target && !IsWindow(target))) {
        HideNow();
        return;
    }
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(below, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
        return;
    }
    const RECT area = monitor.rcWork;
    const int width = area.right - area.left;
    const int height = area.bottom - area.top;
    const auto local = [&area](RECT r) {
        OffsetRect(&r, -area.left, -area.top);
        return Rect{r.left, r.top, r.right, r.bottom};
    };

    try {
        // Le bureau (fond et icônes) sert d'arrière-plan, à l'échelle 1:1 : seule
        // la partie au-dessus de la barre (la zone de travail) est montrée. Étirer
        // tout le bureau sur la zone de travail l'aplatissait (01/12/2026).
        const HWND desktop = FindWindowW(L"Progman", nullptr);
        desktopRect_ = {0, 0, width, height};
        RECT desktopWindow{};
        hasDesktopSource_ = desktop && GetWindowRect(desktop, &desktopWindow);
        if (hasDesktopSource_) {
            desktopSource_ = {area.left - desktopWindow.left, area.top - desktopWindow.top,
                              area.right - desktopWindow.left,
                              area.bottom - desktopWindow.top};
        }
        if (!desktop_) {
            desktop_ = DwmThumbnail(backdrop_, desktop);
        }

        // Les plaques sont dessinées de l'arrière vers l'avant, comme les
        // fenêtres : celle du dessus recouvre les autres de son verre et de son
        // ombre.
        const auto toF = [](const Rect& r) {
            return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top),
                               static_cast<float>(r.right), static_cast<float>(r.bottom));
        };
        const HWND foreground = GetForegroundWindow();
        const HWND active = foreground ? GetAncestor(foreground, GA_ROOTOWNER) : nullptr;
        std::vector<std::pair<int, PeekSheet>> sheets;
        for (const HWND other : others) {
            if (other != target && !IsIconic(other)) {
                const Placement placement = VisiblePlacement(other);
                if (placement.valid) {
                    PeekSheet sheet;
                    sheet.rect = toF(local(placement.bounds));
                    sheet.active = other == foreground || other == active;
                    sheet.maximized = IsZoomed(other) != FALSE;
                    sheets.emplace_back(ZOrderRank(other), sheet);
                }
            }
        }
        std::stable_sort(sheets.begin(), sheets.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first; });
        sheets_.clear();
        for (const auto& sheet : sheets) {
            sheets_.push_back(sheet.second);
        }
        screenRect_ = local(monitor.rcMonitor);

        target_ = target ? DwmThumbnail(overlay_, target) : DwmThumbnail();
        targetRect_ = {};
        const Placement placement = target ? VisiblePlacement(target) : Placement{};
        if (placement.valid) {
            targetRect_ = local(placement.bounds);
            // La miniature d'une fenêtre peut inclure ses bords invisibles : on
            // la centre sur le contour visible, à l'échelle réelle.
            const Size source = target_.SourceSize();
            const int boundsWidth = targetRect_.right - targetRect_.left;
            const int boundsHeight = targetRect_.bottom - targetRect_.top;
            if (!IsIconic(target) && source.width >= boundsWidth &&
                source.width - boundsWidth <= 32 && source.height >= boundsHeight &&
                source.height - boundsHeight <= 32) {
                const int left = targetRect_.left - (source.width - boundsWidth) / 2;
                targetRect_ = {left, targetRect_.top, left + source.width,
                               targetRect_.top + source.height};
            }
        }
    } catch (...) {
        HideNow();
        return;
    }

    const bool appearing = !visible_ || closing_;
    if (!visible_) {
        progress_ = 0.0f;
    }
    visible_ = true;
    closing_ = false;
    LetClicksThrough(false);
    // Avant de montrer les fenêtres : pas d'image déjà opaque.
    ApplyOpacity();
    SetWindowPos(overlay_, below, area.left, area.top, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowPos(backdrop_, overlay_, area.left, area.top, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Paint(width, height);
    ApplyOpacity();
    if (appearing) {
        // Une fois l'image prête : la préparer peut durer presque autant que le
        // fondu, qui passerait inaperçu.
        StartFade();
    }
}

void PeekWindow::Hide() noexcept {
    if (!visible_ || closing_) {
        return;
    }
    closing_ = true;
    LetClicksThrough(true);
    StartFade();
}

void PeekWindow::HideNow() noexcept {
    if (!visible_) {
        return;
    }
    visible_ = false;
    closing_ = false;
    progress_ = 0.0f;
    KillTimer(overlay_, kFadeTimerId);
    ShowWindow(overlay_, SW_HIDE);
    ShowWindow(backdrop_, SW_HIDE);
    desktop_.Reset();
    target_.Reset();
    // Les images plein écran ne sont pas gardées entre deux aperçus.
    overlaySurface_.Discard();
    backdropSurface_.Discard();
}

// Windows ne laisse un clic atteindre une autre application qu'à travers une fenêtre
// à la fois « en couches » et « transparente » ; répondre HTTRANSPARENT ne vaut que
// pour les fenêtres du même fil. Le contenu, composé par DirectComposition et DWM, n'en
// dépend pas.
void PeekWindow::LetClicksThrough(bool through) noexcept {
    constexpr LONG_PTR kThrough = WS_EX_LAYERED | WS_EX_TRANSPARENT;
    for (const HWND layer : {overlay_, backdrop_}) {
        const LONG_PTR style = GetWindowLongPtrW(layer, GWL_EXSTYLE);
        const LONG_PTR wanted = through ? style | kThrough : style & ~kThrough;
        if (wanted != style) {
            SetWindowLongPtrW(layer, GWL_EXSTYLE, wanted);
        }
    }
}

void PeekWindow::StartFade() noexcept {
    steppedAt_ = GetTickCount64();
    SetTimer(overlay_, kFadeTimerId, 15, nullptr);
}

void PeekWindow::StepFade() noexcept {
    const ULONGLONG now = GetTickCount64();
    const float step = static_cast<float>(now - steppedAt_) / kFadeMs;
    steppedAt_ = now;
    progress_ = std::clamp(progress_ + (closing_ ? -step : step), 0.0f, 1.0f);
    if (closing_ && progress_ <= 0.0f) {
        HideNow();
        return;
    }
    ApplyOpacity();
    if (!closing_ && progress_ >= 1.0f) {
        KillTimer(overlay_, kFadeTimerId);
    }
}

void PeekWindow::ApplyOpacity() noexcept {
    desktop_.Show(desktopRect_, progress_, hasDesktopSource_ ? &desktopSource_ : nullptr);
    // La fenêtre visée est souvent déjà à l'écran : elle arrive plus vite que le
    // bureau, sinon elle pâlirait à mi-course.
    const float rest = 1.0f - progress_;
    target_.Show(targetRect_, 1.0f - rest * rest);
    backdropSurface_.SetOpacity(progress_);
    overlaySurface_.SetOpacity(progress_);
}

void PeekWindow::Paint(int width, int height) noexcept {
    const float line = LineWidth(static_cast<int>(GetDpiForWindow(overlay_)));
    const bool hasDesktop = static_cast<bool>(desktop_);
    try {
        backdropSurface_.Draw(backdrop_, width, height, [&](ID2D1DeviceContext* context) {
            if (!hasDesktop) {
                context->Clear(D2D1::ColorF(0.05f, 0.10f, 0.18f, 1.0f));
            }
        });
        const auto toF = [](const Rect& r) {
            return D2D1::RectF(static_cast<float>(r.left), static_cast<float>(r.top),
                               static_cast<float>(r.right), static_cast<float>(r.bottom));
        };
        overlaySurface_.Draw(overlay_, width, height, [&](ID2D1DeviceContext* context) {
            PaintPeekGlass(context, sheets_, line, toF(screenRect_));
        });
    } catch (...) {
    }
}

LRESULT CALLBACK PeekWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                        LPARAM lParam) noexcept {
    auto* self = reinterpret_cast<PeekWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER:
            if (self) {
                self->StepFade();
            }
            return 0;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        case WM_NCDESTROY:
            if (self) {
                (window == self->overlay_ ? self->overlay_ : self->backdrop_) = nullptr;
                SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            }
            break;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace seventaskbar
