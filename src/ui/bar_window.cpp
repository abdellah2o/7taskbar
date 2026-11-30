#include "ui/bar_window.h"

#include <windowsx.h>

#include <dwmapi.h>
#include <shellapi.h>

#include <memory>
#include <type_traits>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "core/geometry.h"
#include "render/glass.h"

namespace seventaskbar {
namespace {

constexpr int kBarHeightDip = 40;
constexpr int kStartZoneWidthDip = 56;
constexpr UINT kAppBarMessage = WM_APP + 1;
constexpr UINT_PTR kEnforceTimerId = 1;
constexpr UINT kEnforceIntervalMs = 500;
// L'Explorateur réaffiche sa barre pendant qu'il applique le masquage
// automatique : on surveille de plus près juste après le démarrage.
constexpr UINT kStartupEnforceIntervalMs = 50;
constexpr int kStartupEnforceTicks = 100;
constexpr int kQuitHotKeyId = 1;
constexpr UINT kMenuQuit = 1;

// Open-Shell (comme Windows) ouvre le menu Démarrer sur la touche Windows.
void SendWindowsKey() noexcept {
    INPUT inputs[2]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1] = inputs[0];
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

struct MenuDestroyer {
    void operator()(HMENU menu) const noexcept { DestroyMenu(menu); }
};

}  // namespace

BarWindow::~BarWindow() {
    if (window_) {
        DestroyWindow(window_);
    }
}

bool BarWindow::Create(HINSTANCE instance) noexcept {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &BarWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kBarWindowClass;
    if (!RegisterClassExW(&windowClass)) {
        return false;
    }
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");
    return CreateWindowExW(
               WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                   WS_EX_NOREDIRECTIONBITMAP,
               kBarWindowClass, L"7taskbar", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
               instance, this) != nullptr;
}

bool BarWindow::Activate() noexcept {
    if (!native_taskbar::Hide()) {
        return false;
    }
    active_ = true;
    if (!appBar_.Register(window_, kAppBarMessage)) {
        Deactivate();
        return false;
    }
    RefreshColorization();
    EnableBlurBehind(window_);  // sans flou, la teinte reste lisible
    Reposition();
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    Redraw();

    StartEnforcing();
    // Sortie d'urgence ; ignorée si la combinaison est déjà prise.
    RegisterHotKey(window_, kQuitHotKeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT,
                   'Q');
    return true;
}

void BarWindow::StartEnforcing() noexcept {
    startupTicksLeft_ = kStartupEnforceTicks;
    SetTimer(window_, kEnforceTimerId, kStartupEnforceIntervalMs, nullptr);
}

void BarWindow::Deactivate() noexcept {
    if (!active_) {
        return;
    }
    active_ = false;
    KillTimer(window_, kEnforceTimerId);
    UnregisterHotKey(window_, kQuitHotKeyId);
    appBar_.Unregister();
    // En cas d'échec, l'état reste sur disque : le processus de surveillance
    // réessaiera à notre sortie.
    native_taskbar::Restore();
}

void BarWindow::Reposition() noexcept {
    if (!active_ || positioning_) {
        return;
    }
    // ABM_SETPOS peut provoquer des messages réentrants.
    positioning_ = true;

    const HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        // D'abord amener la fenêtre sur l'écran visé pour lire son DPI.
        SetWindowPos(window_, nullptr, info.rcMonitor.left, info.rcMonitor.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        const int dpi = static_cast<int>(GetDpiForWindow(window_));
        const Rect screen{info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right,
                          info.rcMonitor.bottom};
        const Rect bar = appBar_.Reserve(screen, ScaleDip(kBarHeightDip, dpi));
        SetWindowPos(window_, fullScreenAppOpen_ ? HWND_BOTTOM : HWND_TOPMOST, bar.left,
                     bar.top, bar.right - bar.left, bar.bottom - bar.top, SWP_NOACTIVATE);
    }

    positioning_ = false;
    Redraw();
}

void BarWindow::Redraw() noexcept {
    RECT client{};
    if (window_ && GetClientRect(window_, &client)) {
        BarVisual visual;
        visual.dpi = static_cast<int>(GetDpiForWindow(window_));
        visual.colorization = colorization_;
        visual.startZoneWidth = ScaleDip(kStartZoneWidthDip, visual.dpi);
        visual.orb = orbPressed_ && orbHover_ ? OrbState::Pressed
                     : orbHover_              ? OrbState::Hover
                                              : OrbState::Normal;
        renderer_.Draw(window_, client.right, client.bottom, visual);
    }
}

bool BarWindow::IsInStartZone(int x, int y) const noexcept {
    RECT client{};
    const int dpi = static_cast<int>(GetDpiForWindow(window_));
    return GetClientRect(window_, &client) && x >= 0 && y >= 0 && y < client.bottom &&
           x < ScaleDip(kStartZoneWidthDip, dpi);
}

void BarWindow::SetOrbState(bool hover, bool pressed) noexcept {
    if (hover != orbHover_ || pressed != orbPressed_) {
        orbHover_ = hover;
        orbPressed_ = pressed;
        Redraw();
    }
}

void BarWindow::RefreshColorization() noexcept {
    DWORD color = 0;
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&color, &opaque))) {
        colorization_ = color;
    }
}

void BarWindow::ShowContextMenu(POINT screenPoint) noexcept {
    const std::unique_ptr<std::remove_pointer_t<HMENU>, MenuDestroyer> menu(CreatePopupMenu());
    if (!menu || !AppendMenuW(menu.get(), MF_STRING, kMenuQuit,
                              L"Quitter 7taskbar\tCtrl+Alt+Maj+Q")) {
        return;
    }
    // Nécessaire pour que le menu se ferme en cliquant ailleurs.
    SetForegroundWindow(window_);
    const int choice = TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_BOTTOMALIGN,
                                      screenPoint.x, screenPoint.y, 0, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    if (choice == static_cast<int>(kMenuQuit)) {
        PostMessageW(window_, WM_CLOSE, 0, 0);
    }
}

void BarWindow::OnExplorerRestarted() noexcept {
    if (!active_) {
        return;
    }
    appBar_.Forget();
    native_taskbar::Hide();
    appBar_.Register(window_, kAppBarMessage);
    StartEnforcing();
    Reposition();
}

LRESULT CALLBACK BarWindow::WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<BarWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<BarWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->HandleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT BarWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        OnExplorerRestarted();
        return 0;
    }
    switch (message) {
        case kAppBarMessage:
            if (wParam == ABN_POSCHANGED) {
                Reposition();
            } else if (wParam == ABN_FULLSCREENAPP) {
                fullScreenAppOpen_ = lParam != 0;
                SetWindowPos(window_, fullScreenAppOpen_ ? HWND_BOTTOM : HWND_TOPMOST, 0, 0,
                             0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ACTIVATE:
            appBar_.NotifyActivate();
            break;
        case WM_WINDOWPOSCHANGED:
            appBar_.NotifyPositionChanged();
            break;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            Reposition();
            return 0;
        case WM_DWMCOLORIZATIONCOLORCHANGED:
            RefreshColorization();
            Redraw();
            return 0;
        case WM_PAINT:
            ValidateRect(window_, nullptr);
            Redraw();
            return 0;
        case WM_TIMER:
            if (wParam == kEnforceTimerId && active_) {
                native_taskbar::EnforceHidden();
                if (startupTicksLeft_ > 0 && --startupTicksLeft_ == 0) {
                    SetTimer(window_, kEnforceTimerId, kEnforceIntervalMs, nullptr);
                }
            }
            return 0;
        case WM_HOTKEY:
            if (wParam == static_cast<WPARAM>(kQuitHotKeyId)) {
                PostMessageW(window_, WM_CLOSE, 0, 0);
            }
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            SetOrbState(IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)),
                        orbPressed_);
            return 0;
        }
        case WM_MOUSELEAVE:
            SetOrbState(false, orbPressed_);
            return 0;
        case WM_LBUTTONDOWN:
            if (IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                SetCapture(window_);
                SetOrbState(true, true);
            }
            return 0;
        case WM_LBUTTONUP: {
            const bool clicked =
                orbPressed_ &&
                IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (orbPressed_) {
                ReleaseCapture();
            }
            if (clicked) {
                SendWindowsKey();
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            SetOrbState(orbHover_, false);
            return 0;
        case WM_RBUTTONUP: {
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(window_, &point);
            ShowContextMenu(point);
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(window_);
            return 0;
        case WM_ENDSESSION:
            if (wParam) {
                Deactivate();
            }
            return 0;
        case WM_DESTROY:
            Deactivate();
            renderer_.Discard();
            PostQuitMessage(0);
            return 0;
        case WM_NCDESTROY: {
            const HWND window = window_;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            window_ = nullptr;
            return DefWindowProcW(window, message, wParam, lParam);
        }
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace seventaskbar
