#include "ui/panel_window.h"

#include <windowsx.h>

#include <dwmapi.h>

#include <cmath>
#include <optional>
#include <utility>

#include "core/wallpaper_layout.h"
#include "render/metrics.h"
#include "render/window_frame.h"
#include "shell/screen_capture.h"

namespace seventaskbar {
namespace {

constexpr UINT_PTR kWatchTimerId = 100;  // réservé : les fenêtres dérivées partent de 1
constexpr UINT kWatchIntervalMs = 40;
// Flou du verre de Windows 7, mesuré : écart type de 4 unités (docs/calibrage-win7.md).
constexpr float kGlassBlurDip = 4.0f;

bool MouseButtonsDown() noexcept {
    for (const int button : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) {
        if (GetAsyncKeyState(button) & 0x8000) {
            return true;
        }
    }
    return false;
}

bool Inside(const Rect& r, const POINT& p) noexcept { return Contains(r, p.x, p.y); }

}  // namespace

PanelWindow::~PanelWindow() {
    if (window_) {
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        surface_.Discard();
        DestroyWindow(window_);
    }
}

bool PanelWindow::Create(HINSTANCE instance) noexcept {
    instance_ = instance;
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &PanelWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = ClassName();
    RegisterClassExW(&windowClass);
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP,
                              ClassName(), L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance,
                              this);
    if (!window_ || !shadow_.Create(instance)) {
        return false;
    }
    // Le cadre, ses coins et son ombre sont les nôtres ; elle s'ouvre d'un coup, comme
    // sous Windows 7.
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    const BOOL disabled = TRUE;
    DwmSetWindowAttribute(window_, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                               WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, window_,
                               nullptr, instance, nullptr);
    return true;
}

bool PanelWindow::Toggle(const Rect& anchor, int barTop, std::uint32_t colorization) noexcept {
    if (visible_) {
        Hide();
        return true;
    }
    return Show(anchor, barTop, colorization);
}

bool PanelWindow::Show(const Rect& anchor, int barTop, std::uint32_t colorization) noexcept {
    const RECT place{anchor.left, anchor.top, anchor.right, anchor.bottom};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!window_ ||
        !GetMonitorInfoW(MonitorFromRect(&place, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return false;
    }
    const Rect screen{monitor.rcMonitor.left, monitor.rcMonitor.top, monitor.rcMonitor.right,
                      monitor.rcMonitor.bottom};
    // Déplacée d'abord sur le bon écran : son DPI en dépend.
    SetWindowPos(window_, nullptr, anchor.left, barTop - 1, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    dpi_ = static_cast<int>(GetDpiForWindow(window_));
    if (dpi_ <= 0) {
        dpi_ = kBaseDpi;
    }
    anchor_ = anchor;
    colorization_ = colorization;
    frame_ = PlacePanel(anchor, barTop, screen, DipSize(), dpi_);
    if (!OnOpen()) {
        return false;
    }
    CaptureBehind(screen);
    visible_ = true;
    Redraw();  // avant de la montrer : pas d'image vide
    previous_ = GetForegroundWindow();
    SetWindowPos(window_, HWND_TOPMOST, frame_.left, frame_.top, frame_.right - frame_.left,
                 frame_.bottom - frame_.top, SWP_SHOWWINDOW);
    const int margin = ScaleDip(kPanelShadowDip, dpi_);
    shadow_.Show({frame_.left - margin, frame_.top - margin, frame_.right + margin,
                  frame_.bottom + margin},
                 window_, [&](ID2D1DeviceContext* context) {
                     const auto m = static_cast<float>(margin);
                     PaintWindowShadow(
                         context,
                         D2D1::RectF(m, m, m + static_cast<float>(frame_.right - frame_.left),
                                     m + static_cast<float>(frame_.bottom - frame_.top)),
                         true, LineWidth(dpi_));
                 });
    SetForegroundWindow(window_);
    SetFocus(window_);
    buttonsDown_ = MouseButtonsDown();  // le clic qui vient d'ouvrir la fenêtre
    SetTimer(window_, kWatchTimerId, kWatchIntervalMs, nullptr);
    return true;
}

void PanelWindow::Hide() noexcept {
    if (!visible_) {
        return;
    }
    visible_ = false;
    KillTimer(window_, kWatchTimerId);
    if (GetCapture() == window_) {
        ReleaseCapture();
    }
    OnClose();
    // Rien n'a pris le premier plan entre-temps : on le rend.
    const HWND previous = std::exchange(previous_, nullptr);
    if (GetForegroundWindow() == window_ && previous && IsWindow(previous)) {
        SetForegroundWindow(previous);
    }
    shadow_.Hide();
    ShowWindow(window_, SW_HIDE);
    surface_.Discard();
    backdrop_.Reset();
    behind_.reset();
}

void PanelWindow::CaptureBehind(const Rect& screen) noexcept {
    behind_.reset();
    const int margin = ScaleDip(static_cast<int>(3.0f * kGlassBlurDip), dpi_) + 2;
    const Rect area = Intersect({frame_.left - margin, frame_.top - margin,
                                 frame_.right + margin, frame_.bottom + margin},
                                screen);
    try {
        if (std::optional<WallpaperStrip> strip = CaptureScreen(area)) {
            behind_ = std::make_shared<const WallpaperStrip>(std::move(*strip));
        }
    } catch (...) {
    }
}

void PanelWindow::Redraw() noexcept {
    if (!visible_) {
        return;
    }
    const int width = frame_.right - frame_.left;
    const int height = frame_.bottom - frame_.top;
    try {
        surface_.Draw(window_, width, height, [&](ID2D1DeviceContext* context) {
            AeroPanelStyle style;
            style.dpi = dpi_;
            style.colorization = colorization_;
            style.behind = backdrop_.Get(context, surface_.generation(), behind_.get(),
                                         kGlassBlurDip * static_cast<float>(dpi_) / 96.0f,
                                         frame_.left, frame_.top, width, height);
            Paint(context, style, text_);
        });
    } catch (...) {
    }
}

void PanelWindow::SetTip(UINT id, const Rect& dip, const std::wstring& text) noexcept {
    if (!tooltip_) {
        return;
    }
    TOOLINFOW tool{};
    tool.cbSize = TTTOOLINFOW_V2_SIZE;
    tool.hwnd = window_;
    tool.uId = id;
    SendMessageW(tooltip_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    if (text.empty()) {
        return;
    }
    tool.uFlags = TTF_SUBCLASS;
    tool.rect = {ScaleDip(dip.left, dpi_), ScaleDip(dip.top, dpi_), ScaleDip(dip.right, dpi_),
                 ScaleDip(dip.bottom, dpi_)};
    tool.lpszText = const_cast<wchar_t*>(text.c_str());  // copié par l'infobulle
    SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
}

void PanelWindow::WatchClicks() noexcept {
    const bool down = MouseButtonsDown();
    if (down && !buttonsDown_) {
        POINT cursor{};
        GetCursorPos(&cursor);
        if (GetCapture() != window_ && !Inside(frame_, cursor) && !Inside(anchor_, cursor)) {
            Hide();
            return;
        }
    }
    buttonsDown_ = down;
}

LRESULT CALLBACK PanelWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                         LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<PanelWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<PanelWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT PanelWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    switch (message) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Hide();
            }
            return 0;
        case WM_TIMER:
            if (wParam == kWatchTimerId) {
                WatchClicks();
            } else if (visible_) {
                OnTimer(wParam);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, OverLink() ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            [[fallthrough]];
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK: {
            const double unit = static_cast<double>(dpi_) / kBaseDpi;
            OnMouse(message, GET_X_LPARAM(lParam) / unit, GET_Y_LPARAM(lParam) / unit);
            return 0;
        }
        case WM_MOUSELEAVE:
            OnMouseLeave();
            return 0;
        case WM_MOUSEWHEEL:
            OnWheel(GET_WHEEL_DELTA_WPARAM(wParam),
                    (GET_KEYSTATE_WPARAM(wParam) & (MK_SHIFT | MK_CONTROL)) != 0);
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
            } else {
                OnKey(wParam);
            }
            return 0;
        case WM_KEYUP:
            OnKeyUp(wParam);
            return 0;
        case WM_CHAR:
            if (visible_) {  // celui d'Échap arrive une fois la fenêtre fermée
                OnCharacter(static_cast<wchar_t>(wParam));
            }
            return 0;
        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
            Hide();  // rouverte à la bonne place au prochain clic
            return 0;
        case WM_PAINT:
            ValidateRect(window_, nullptr);
            Redraw();
            return 0;
        case WM_NCDESTROY: {
            const HWND window = window_;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            window_ = nullptr;
            tooltip_ = nullptr;  // détruite avec elle
            return DefWindowProcW(window, message, wParam, lParam);
        }
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace seventaskbar
