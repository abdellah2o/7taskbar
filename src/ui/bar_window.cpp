#include "ui/bar_window.h"

#include <windowsx.h>

#include <dwmapi.h>
#include <shellapi.h>

#include <memory>
#include <utility>
#include <type_traits>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "core/geometry.h"
#include "core/layout.h"
#include "render/glass.h"
#include "render/metrics.h"
#include "shell/accent.h"
#include "shell/window_actions.h"

namespace seventaskbar {
namespace {

// Environ 60 images par seconde ; la présentation est calée sur l'écran.
constexpr UINT_PTR kFrameTimerId = 3;
constexpr UINT kFrameIntervalMs = 15;
// Balayage de secours : changements sans notification (bureaux virtuels, etc.).
constexpr UINT_PTR kSweepTimerId = 2;
constexpr UINT kSweepIntervalMs = 1000;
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
    try {
        tasks_ = std::make_unique<TaskList>();
    } catch (...) {
        Deactivate();
        return false;
    }
    shellHookMessage_ = RegisterWindowMessageW(L"SHELLHOOK");
    RegisterShellHookWindow(window_);
    SetTimer(window_, kSweepTimerId, kSweepIntervalMs, nullptr);

    RefreshColorization();
    EnableBlurBehind(window_);  // sans flou, la teinte reste lisible
    Reposition();
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    RefreshTasks();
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
    KillTimer(window_, kSweepTimerId);
    KillTimer(window_, kFrameTimerId);
    animating_ = false;
    DeregisterShellHookWindow(window_);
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
    if (!window_ || !GetClientRect(window_, &client)) {
        return;
    }
    try {
        BarVisual visual;
        visual.dpi = Dpi();
        visual.colorization = colorization_;
        visual.startZoneWidth = ScaleDip(kStartZoneWidthDip, visual.dpi);
        visual.orb = orbPressed_ && orbHover_ ? OrbState::Pressed
                     : orbHover_              ? OrbState::Hover
                                              : OrbState::Normal;
        visual.iconSize = IconSize();
        if (tasks_) {
            const std::vector<Rect> rects = ButtonRects();
            for (std::size_t i = 0; i < rects.size(); ++i) {
                const Task& task = tasks_->tasks()[i];
                ButtonVisual button;
                button.bounds = rects[i];
                button.icon = task.icon;
                button.active = task.window == tasks_->active();
                button.hover = task.hover.value;
                button.cursorX = static_cast<float>(cursorX_);
                button.pressed =
                    task.window == hoverTask_ && task.window == pressedTask_;
                if (task.attentionSince) {
                    const std::chrono::duration<float, std::milli> since =
                        std::chrono::steady_clock::now() - *task.attentionSince;
                    button.attention = AttentionLevel(since.count());
                }
                visual.buttons.push_back(std::move(button));
            }
        }
        renderer_.Draw(window_, client.right, client.bottom, visual);
    } catch (...) {
        // Manque de mémoire : on garde l'image précédente.
    }
}

int BarWindow::Dpi() const noexcept { return static_cast<int>(GetDpiForWindow(window_)); }

int BarWindow::IconSize() const noexcept { return ScaleDip(kIconSizeDip, Dpi()); }

std::vector<Rect> BarWindow::ButtonRects() const {
    RECT client{};
    if (!tasks_ || !GetClientRect(window_, &client)) {
        return {};
    }
    const int dpi = Dpi();
    return LayoutButtons(ScaleDip(kStartZoneWidthDip, dpi), client.right, client.bottom,
                         tasks_->tasks().size(), ScaleDip(kButtonWidthDip, dpi),
                         ScaleDip(kButtonGapDip, dpi));
}

HWND BarWindow::TaskAt(int x, int y) const noexcept {
    try {
        const auto index = HitTest(ButtonRects(), x, y);
        return index ? tasks_->tasks()[*index].window : nullptr;
    } catch (...) {
        return nullptr;
    }
}

void BarWindow::RefreshTasks() noexcept {
    // L'interrogation d'une autre fenêtre peut laisser entrer d'autres messages.
    if (!active_ || !tasks_ || refreshing_) {
        return;
    }
    refreshing_ = true;
    try {
        bool changed = tasks_->Refresh(IconSize());
        changed = tasks_->UpdateActive(GetForegroundWindow()) || changed;
        if (changed) {
            // Un bouton a pu apparaître sous le curseur immobile.
            tasks_->SetHover(hoverTask_);
            StartAnimating();
        }
        if (changed) {
            Redraw();
        }
    } catch (...) {
        // Nouvel essai au prochain balayage.
    }
    refreshing_ = false;
}

void BarWindow::OnShellHook(WPARAM code, HWND target) noexcept {
    if (!active_ || !tasks_) {
        return;
    }
    switch (code) {
        case HSHELL_WINDOWCREATED:
        case HSHELL_WINDOWDESTROYED:
        case HSHELL_WINDOWACTIVATED:
        case HSHELL_RUDEAPPACTIVATED:
            RefreshTasks();
            break;
        case HSHELL_REDRAW:
            if (refreshing_) {
                break;
            }
            refreshing_ = true;
            try {
                if (tasks_->RefreshIcon(target, IconSize())) {
                    Redraw();
                }
            } catch (...) {
            }
            refreshing_ = false;
            break;
        case HSHELL_FLASH:
            if (tasks_->RequestAttention(target, std::chrono::steady_clock::now())) {
                StartAnimating();
                Redraw();
            }
            break;
        default:
            break;
    }
}

void BarWindow::SetButtonState(HWND hover, HWND pressed) noexcept {
    if (hover != hoverTask_ || pressed != pressedTask_) {
        hoverTask_ = hover;
        pressedTask_ = pressed;
        if (tasks_) {
            tasks_->SetHover(hover);
            StartAnimating();
        }
        Redraw();
    }
}

void BarWindow::StartAnimating() noexcept {
    if (!animating_ && active_) {
        animating_ = true;
        lastFrame_ = std::chrono::steady_clock::now();
        SetTimer(window_, kFrameTimerId, kFrameIntervalMs, nullptr);
    }
}

void BarWindow::OnFrame() noexcept {
    const auto now = std::chrono::steady_clock::now();
    const std::chrono::duration<float, std::milli> elapsed = now - lastFrame_;
    lastFrame_ = now;
    if (!tasks_ || !tasks_->Animate(elapsed.count(), now)) {
        KillTimer(window_, kFrameTimerId);
        animating_ = false;
    }
    Redraw();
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
    if (const auto color = QueryGlassColor()) {
        colorization_ = *color;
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
    if (shellHookMessage_ != 0 && message == shellHookMessage_) {
        OnShellHook(wParam, reinterpret_cast<HWND>(lParam));
        return 0;
    }
    switch (message) {
        case kQueryTaskCountMessage:
            return tasks_ ? static_cast<LRESULT>(tasks_->tasks().size()) : 0;
        case kQueryTaskWindowMessage:
            return tasks_ && wParam < tasks_->tasks().size()
                       ? reinterpret_cast<LRESULT>(tasks_->tasks()[wParam].window)
                       : 0;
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
        case WM_SETTINGCHANGE:
            if (lParam && lstrcmpW(reinterpret_cast<const wchar_t*>(lParam),
                                   L"ImmersiveColorSet") == 0) {
                RefreshColorization();
                Redraw();
            }
            break;
        case WM_DWMCOLORIZATIONCOLORCHANGED:
            RefreshColorization();
            Redraw();
            return 0;
        case WM_PAINT:
            ValidateRect(window_, nullptr);
            Redraw();
            return 0;
        case WM_TIMER:
            if (wParam == kFrameTimerId) {
                OnFrame();
            }
            if (wParam == kSweepTimerId) {
                RefreshTasks();
            }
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
            const bool moved = cursorX_ != GET_X_LPARAM(lParam);
            cursorX_ = GET_X_LPARAM(lParam);
            SetOrbState(IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)),
                        orbPressed_);
            const HWND under = TaskAt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (under == hoverTask_ && under && moved) {
                Redraw();  // le halo suit le curseur
            }
            SetButtonState(under, pressedTask_);
            return 0;
        }
        case WM_MOUSELEAVE:
            SetOrbState(false, orbPressed_);
            SetButtonState(nullptr, pressedTask_);
            return 0;
        case WM_LBUTTONDOWN:
            if (IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                SetCapture(window_);
                SetOrbState(true, true);
            } else if (const HWND task =
                           TaskAt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                SetCapture(window_);
                SetButtonState(task, task);
            }
            return 0;
        case WM_LBUTTONUP: {
            const bool clicked =
                orbPressed_ &&
                IsInStartZone(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            // Un clic compte s'il se termine sur le bouton où il a commencé.
            const HWND pressed = pressedTask_;
            const bool taskClicked =
                pressed &&
                TaskAt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)) == pressed;
            if (orbPressed_ || pressed) {
                ReleaseCapture();
            }
            if (clicked) {
                SendWindowsKey();
            } else if (taskClicked && tasks_) {
                // La barre ne prend pas le focus : le premier plan est inchangé.
                tasks_->UpdateActive(GetForegroundWindow());
                ClickTaskWindow(pressed, tasks_->active() == pressed);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            SetOrbState(orbHover_, false);
            SetButtonState(hoverTask_, nullptr);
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
            // `tasks_` n'est pas libéré ici : ce message peut arriver pendant
            // qu'un appel COM de la liste pompe la file de messages.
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
