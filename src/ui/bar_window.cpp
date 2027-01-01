#include "ui/bar_window.h"

#include <windowsx.h>

#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <utility>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "core/geometry.h"
#include "core/layout.h"
#include "core/wallpaper_layout.h"
#include "render/glass.h"
#include "render/metrics.h"
#include "shell/accent.h"
#include "shell/apps.h"
#include "shell/openshell_button.h"
#include "shell/journal.h"
#include "shell/native_surface.h"
#include "shell/startup.h"
#include "shell/window_actions.h"
#include "ui/jump_menu.h"
#include "ui/popup_menu.h"
#include "ui/settings_window.h"

namespace seventaskbar {
namespace {

constexpr UINT kAppBarMessage = WM_APP + 1;
constexpr UINT_PTR kEnforceTimerId = 1;
constexpr UINT kEnforceIntervalMs = 500;
// L'Explorateur réaffiche sa barre pendant qu'il applique le masquage
// automatique : on surveille de plus près juste après le démarrage.
constexpr UINT kStartupEnforceIntervalMs = 50;
constexpr int kStartupEnforceTicks = 100;
// Balayage de secours : changements sans notification (bureaux virtuels,
// configuration, etc.).
constexpr UINT_PTR kSweepTimerId = 2;
constexpr UINT kSweepIntervalMs = 1000;
// Environ 60 images par seconde ; la présentation est calée sur l'écran.
constexpr UINT_PTR kFrameTimerId = 3;
// Tant qu'une fenêtre plein écran existe : suivi du premier plan.
constexpr UINT_PTR kFullscreenTimerId = 4;
// Fenêtre sous la barre : détectée toutes les 100 ms ; tant qu'il y en a une, ses
// images sont reprises à la fréquence de l'écran (FramePacer).
constexpr UINT_PTR kBehindTimerId = 5;
constexpr UINT kBehindIdleMs = 100;
constexpr UINT kBehindFrameMessage = WM_APP + 2;
// La barre de Windows a fini de changer (ApplyNative) : wParam, affichée ou non ; lParam,
// réussite.
constexpr UINT kNativeAppliedMessage = WM_APP + 3;
constexpr UINT kFullscreenIntervalMs = 100;
constexpr UINT kFrameIntervalMs = 15;
// Une pulsation d'une seconde reste fluide à 30 images par seconde.
constexpr UINT kSlowFrameIntervalMs = 31;
constexpr int kQuitHotKeyId = 1;
// Déplacement au-delà duquel un appui devient un glissement.
constexpr int kDragThresholdDip = 5;
// Fondus du bouton Démarrer : comme le survol des boutons, appui plus vif.
constexpr float kOrbHoverInMs = 120.0f;
constexpr float kOrbHoverOutMs = 320.0f;
constexpr float kOrbPressInMs = 60.0f;
constexpr float kOrbPressOutMs = 160.0f;

enum MenuCommand : UINT {
    kMenuNone = 0,
    kMenuQuit,
    kMenuImportPins,
    kMenuOpenConfig,
    kMenuSettings,
    kMenuStartup,
    kMenuNewInstance,
    kMenuTogglePin,
    kMenuRestore,
    kMenuMinimize,
    kMenuClose,
    kMenuFirstWindow = 100,
};

// Open-Shell (comme Windows) ouvre le menu Démarrer sur la touche Windows.
void SendWindowsKey() noexcept {
    INPUT inputs[2]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1] = inputs[0];
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

std::wstring WindowTitle(HWND window) {
    // Lit le titre sans envoyer de message à une application peut-être bloquée.
    wchar_t title[256] = {};
    const int length =
        InternalGetWindowText(window, title, static_cast<int>(std::size(title)));
    return length > 0 ? std::wstring(title, static_cast<std::size_t>(length))
                      : std::wstring(L"(sans titre)");
}

// Les opérations sur la liste appellent COM, qui laisse entrer d'autres
// messages : tant que la garde existe, rien d'autre ne réorganise les boutons.
class ListGuard {
public:
    explicit ListGuard(bool& busy) noexcept : busy_(busy), previous_(busy) { busy_ = true; }
    ~ListGuard() { busy_ = previous_; }
    ListGuard(const ListGuard&) = delete;
    ListGuard& operator=(const ListGuard&) = delete;

private:
    bool& busy_;
    bool previous_;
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
    windowClass.style = CS_DBLCLKS;
    windowClass.lpfnWndProc = &BarWindow::WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kBarWindowClass;
    if (!RegisterClassExW(&windowClass)) {
        return false;
    }
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");
    if (!CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                             WS_EX_NOREDIRECTIONBITMAP,
                         kBarWindowClass, L"7taskbar", WS_POPUP, 0, 0, 0, 0, nullptr,
                         nullptr, instance, this)) {
        return false;
    }
    // La place de la barre d'abord quand la barre native n'en réserve aucune
    // (masquage automatique, cas de l'ouverture de session) : la zone de travail
    // passe directement de tout l'écran à la hauteur voulue. Si la barre native
    // est visible, la nôtre se poserait au-dessus d'elle jusqu'à l'activation :
    // Activate la réserve juste après l'avoir masquée. Seule la configuration
    // (hauteur) est nécessaire ; un échec n'empêche rien, Activate réessaiera.
    try {
        config_ = std::make_unique<ConfigStore>();
        config_->Reload();
        if (native_taskbar::IsAutoHide()) {
            ReserveWorkArea();
        }
    } catch (...) {
        config_.reset();
    }
    try {
        flyout_ = std::make_unique<ThumbnailFlyout>();
        if (!flyout_->Create(instance, [this](std::uint64_t id) {
                return FlyoutSourceFor(id);
            })) {
            flyout_.reset();  // la barre fonctionne sans miniatures
        }
    } catch (...) {
        flyout_.reset();
    }
    tip_.Create(instance, window_);  // sans infobulle, la barre fonctionne
    CreateNotificationArea(instance);
    return true;
}

void BarWindow::CreateNotificationArea(HINSTANCE instance) noexcept {
    try {
        notification_ = std::make_unique<NotificationArea>();
        NotificationArea::Host host;
        host.window = window_;
        // Une icône arrivée ou partie change aussi les positions.
        host.redraw = [this] {
            LayoutNotificationArea();
            Redraw();
        };
        host.windows = [this] {
            std::vector<HWND> windows;
            if (list_) {
                for (const BarButton& button : list_->buttons()) {
                    for (const WindowId window : button.model.windows) {
                        windows.push_back(ToWindow(window));
                    }
                }
            }
            return windows;
        };
        host.showNative = [this](bool show) { ShowNative(show); };
        host.closeMenus = [this] {
            if (flyout_) {
                flyout_->Dismiss(hoverButton_);
            }
        };
        // Notre propre diffusion de TaskbarCreated ne doit pas être prise pour un
        // redémarrage de l'Explorateur.
        host.announceBroadcast = [this] { ++ownBroadcasts_; };
        if (!notification_->Create(instance, std::move(host))) {
            notification_.reset();
        }
    } catch (...) {
        notification_.reset();
    }
}

void BarWindow::ApplyNotificationConfig() noexcept {
    if (!notification_ || !config_) {
        return;
    }
    notification_->ApplyConfig(config_->config(), GlassColor());
}

void BarWindow::LayoutNotificationArea() noexcept {
    RECT client{};
    if (notification_ && GetClientRect(window_, &client)) {
        notification_->Layout(client.right, client.bottom, Dpi());
    }
}

bool BarWindow::InNotificationArea(int x, int y) const noexcept {
    return notification_ && notification_->Contains(x, y);
}

bool BarWindow::Activate() noexcept {
    try {
        if (!config_) {
            config_ = std::make_unique<ConfigStore>();
            config_->Reload();
        }
        list_ = std::make_unique<ButtonList>();
    } catch (...) {
        return false;
    }
    // Barre native visible jusqu'ici (sinon Create a déjà réservé la place) : la
    // réserver avant de la masquer poserait la nôtre au-dessus d'elle pendant
    // toute l'animation de masquage (environ 1 s, mesuré). Elle est réservée
    // aussitôt après.
    if (!native_taskbar::Hide()) {
        return false;
    }
    active_ = true;
    knownNative_ = native_taskbar::FindNative();
    WriteJournal(L"Barre activée");
    // La barre native libère sa place : la nôtre descend tout de suite au bord.
    if (!ReserveWorkArea()) {
        Deactivate();
        return false;
    }
    shellHookMessage_ = RegisterWindowMessageW(L"SHELLHOOK");
    RegisterShellHookWindow(window_);
    SetTimer(window_, kSweepTimerId, kSweepIntervalMs, nullptr);
    SetTimer(window_, kBehindTimerId, kBehindIdleMs, nullptr);

    RefreshOpenShellColor();
    RefreshColorization();
    RefreshStartImage();
    ApplyBackdrop();
    Reposition();
    ShowWindow(window_, SW_SHOWNOACTIVATE);
    ApplyNotificationConfig();
    LayoutNotificationArea();
    try {
        const ListGuard guard(listBusy_);
        iconPixels_ = IconSize();
        list_->SetPins(config_->config().pins, iconPixels_);
    } catch (...) {
    }
    RefreshButtons();
    Redraw();

    StartEnforcing();
    // Sans ce suivi, la barre fonctionne : une fenêtre pourra passer dessous.
    resizeGuard_.Start([this](int& barTop, HMONITOR& monitor) {
        RECT bar{};
        if (!active_ || belowFullscreen_ || !IsWindowVisible(window_) ||
            !GetWindowRect(window_, &bar)) {
            return false;
        }
        barTop = bar.top;
        monitor = MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST);
        return true;
    });
    // Sortie d'urgence ; ignorée si la combinaison est déjà prise.
    RegisterHotKey(window_, kQuitHotKeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT,
                   'Q');
    return true;
}

void BarWindow::StartEnforcing() noexcept {
    startupTicksLeft_ = kStartupEnforceTicks;
    SetTimer(window_, kEnforceTimerId, kStartupEnforceIntervalMs, nullptr);
}

bool BarWindow::IsFullscreen(HWND window) const noexcept {
    if (!window || !IsWindow(window) || !IsWindowVisible(window) || IsIconic(window)) {
        return false;
    }
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId()) {
        return false;
    }
    // Le bureau recouvre aussi l'écran.
    wchar_t name[32] = {};
    GetClassNameW(window, name, static_cast<int>(std::size(name)));
    if (lstrcmpW(name, L"Progman") == 0 || lstrcmpW(name, L"WorkerW") == 0) {
        return false;
    }
    const HMONITOR monitor = MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    RECT rect{};
    if (MonitorFromWindow(window, MONITOR_DEFAULTTONULL) != monitor ||
        !GetMonitorInfoW(monitor, &info) || !GetWindowRect(window, &rect)) {
        return false;
    }
    return Covers({rect.left, rect.top, rect.right, rect.bottom},
                  {info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right,
                   info.rcMonitor.bottom});
}

bool BarWindow::IsStartMenu(HWND window) noexcept {
    if (!window) {
        return false;
    }
    wchar_t name[64] = {};
    GetClassNameW(window, name, static_cast<int>(std::size(name)));
    if (lstrcmpW(name, L"OpenShell.CMenuContainer") == 0) {
        return true;
    }
    // Menu Démarrer et recherche de Windows : processus dédiés.
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) {
        return false;
    }
    wchar_t path[MAX_PATH] = {};
    DWORD length = static_cast<DWORD>(std::size(path));
    const bool read = QueryFullProcessImageNameW(handle, 0, path, &length) != FALSE;
    CloseHandle(handle);
    if (!read) {
        return false;
    }
    const wchar_t* file = wcsrchr(path, L'\\');
    file = file ? file + 1 : path;
    return lstrcmpiW(file, L"StartMenuExperienceHost.exe") == 0 ||
           lstrcmpiW(file, L"SearchHost.exe") == 0 || lstrcmpiW(file, L"SearchApp.exe") == 0;
}

void BarWindow::UpdateFullscreenLayer() noexcept {
    if (!active_) {
        return;
    }
    const HWND foreground = GetForegroundWindow();
    const bool foregroundFullscreen = IsFullscreen(foreground);
    if (foregroundFullscreen) {
        fullscreenWindow_ = foreground;
    } else if (fullscreenWindow_ &&
               (!IsWindow(fullscreenWindow_) || !IsWindowVisible(fullscreenWindow_) ||
                IsIconic(fullscreenWindow_) ||
                (!IsFullscreen(fullscreenWindow_) && foreground != fullscreenWindow_))) {
        // Fermée, réduite, ou sortie du plein écran pendant qu'on est ailleurs.
        fullscreenWindow_ = nullptr;
    }
    const auto processOf = [](HWND window) {
        DWORD process = 0;
        if (window) {
            GetWindowThreadProcessId(window, &process);
        }
        return process;
    };
    const DWORD process = processOf(foreground);
    const FullscreenFocus focus =
        foregroundFullscreen      ? FullscreenFocus::Game
        : IsStartMenu(foreground) ? FullscreenFocus::StartMenu
        : process == 0 || process == GetCurrentProcessId() ||
                process == processOf(fullscreenWindow_)
            ? FullscreenFocus::Neutral
            : FullscreenFocus::Other;
    const bool below = fullscreenLayer_.Update(focus, fullscreenWindow_ != nullptr,
                                               static_cast<long long>(GetTickCount64()));
    if (below != belowFullscreen_) {
        belowFullscreen_ = below;
        if (below && flyout_) {
            flyout_->Dismiss();
        }
        SetWindowPos(window_, below ? HWND_BOTTOM : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    // Suivi rapide seulement tant qu'une fenêtre plein écran peut revenir.
    if (fullscreenWindow_ || fullScreenAppOpen_) {
        SetTimer(window_, kFullscreenTimerId, kFullscreenIntervalMs, nullptr);
    } else {
        KillTimer(window_, kFullscreenTimerId);
    }
}

void BarWindow::KeepOnTop() noexcept {
    if (!active_ || belowFullscreen_ || !IsWindowVisible(window_)) {
        return;
    }
    // La barre a perdu son premier plan permanent (en tête des fenêtres
    // ordinaires, rien ne la recouvre et le parcours ci-dessous ne le voit pas) :
    // ses infobulles, qui dépassent au-dessus d'elle, passaient alors derrière
    // les fenêtres.
    if ((GetWindowLongPtrW(window_, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0) {
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return;
    }
    // Seules les fenêtres au-dessus de la barre sont parcourues : elles sont peu
    // nombreuses tant qu'elle est à sa place.
    int guard = 0;
    for (HWND above = GetWindow(window_, GW_HWNDPREV); above && guard < 512;
         above = GetWindow(above, GW_HWNDPREV), ++guard) {
        if (IsWindowVisible(above) &&
            (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0) {
            SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            return;
        }
    }
}

void BarWindow::Deactivate() noexcept {
    if (!active_) {
        return;
    }
    active_ = false;
    WriteJournal(L"Barre désactivée");
    FinishNativeWork();  // sinon il pourrait remasquer la barre de Windows après nous
    if (flyout_) {
        flyout_->Dismiss();
    }
    // Avant tout : la fenêtre d'hébergement ne doit plus intercepter les messages
    // quand on retire l'AppBar et qu'on restaure la barre native.
    if (notification_) {
        notification_->Shutdown();
    }
    resizeGuard_.Stop();
    KillTimer(window_, kEnforceTimerId);
    KillTimer(window_, kSweepTimerId);
    KillTimer(window_, kFrameTimerId);
    KillTimer(window_, kFullscreenTimerId);
    KillTimer(window_, kBehindTimerId);
    behindPacer_.Stop();
    capturer_.Stop();
    behind_.reset();
    animating_ = false;
    DeregisterShellHookWindow(window_);
    UnregisterHotKey(window_, kQuitHotKeyId);
    appBar_.Unregister();
    // En cas d'échec, l'état reste sur disque : le processus de surveillance
    // réessaiera à notre sortie.
    native_taskbar::Restore();
}

// La barre de Windows prend la place de la nôtre, ou la lui rend.
//
// La nôtre garde sa réservation pendant ce temps : Windows ne retient que la plus haute
// des deux, et les fenêtres agrandies ne changent de taille qu'une fois. La retirer, ou
// la modifier, ferait attendre 500 ms à chaque fois (mesuré).
void BarWindow::ShowNative(bool show) noexcept {
    if (!active_ || show == nativeWanted_) {
        return;
    }
    nativeWanted_ = show;
    if (!show) {
        // À l'écran, l'échange est immédiat : la nôtre devant, puis la sienne cachée.
        SetWindowPos(window_, belowFullscreen_ ? HWND_BOTTOM : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        native_taskbar::HideWindows();
        RefreshButtons();
        Redraw();
    }
    ApplyNative();
}

// Changer le masquage automatique prend jusqu'à 1 s à Windows, qui interroge nos fenêtres
// pendant ce temps : sur un autre fil, un changement à la fois.
void BarWindow::ApplyNative() noexcept {
    if (nativeWork_.joinable()) {
        return;  // OnNativeApplied fera la suite
    }
    try {
        nativeWork_ = std::thread([window = window_, show = nativeWanted_] {
            const bool done = show ? native_taskbar::ShowInstead() : native_taskbar::Hide();
            PostMessageW(window, kNativeAppliedMessage, show, done);
        });
    } catch (...) {
        nativeWanted_ = false;  // la nôtre reste
    }
}

void BarWindow::OnNativeApplied(bool shown, bool done) noexcept {
    FinishNativeWork();
    if (!active_) {
        return;
    }
    if (shown && !done && nativeWanted_ && notification_) {
        notification_->EndReveal();  // barre de Windows introuvable : la nôtre reste
    }
    if (shown != nativeWanted_) {
        ApplyNative();  // un clic entre-temps
    } else if (shown) {
        behindPacer_.Stop();
        ShowWindow(window_, SW_HIDE);
    } else {
        Reposition();
    }
}

// Attend le fil sans cesser de répondre aux messages envoyés par Windows : il en a besoin
// pour finir.
void BarWindow::FinishNativeWork() noexcept {
    if (!nativeWork_.joinable()) {
        return;
    }
    const HANDLE thread = nativeWork_.native_handle();
    while (MsgWaitForMultipleObjects(1, &thread, FALSE, INFINITE, QS_SENDMESSAGE) ==
           WAIT_OBJECT_0 + 1) {
        MSG message;
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | (QS_SENDMESSAGE << 16));
    }
    nativeWork_.join();
}

void BarWindow::Reposition() noexcept {
    // Barre de Windows à notre place : tout est refait quand elle la rend.
    if (!active_ || positioning_ || nativeWanted_ || nativeWork_.joinable()) {
        return;
    }
    // ABM_SETPOS peut provoquer des messages réentrants.
    positioning_ = true;
    if (flyout_) {
        flyout_->Dismiss();
    }
    ReserveWorkArea();
    positioning_ = false;
    RefreshWallpaper();
    // Les icônes sont chargées à la taille en pixels : à refaire si le DPI change.
    if (list_ && IconSize() != iconPixels_) {
        iconPixels_ = IconSize();
        if (!listBusy_) {
            const ListGuard guard(listBusy_);
            try {
                list_->ReloadIcons(iconPixels_);
            } catch (...) {
            }
        } else {
            iconPixels_ = 0;  // nouvel essai au prochain repositionnement
        }
    }
    LayoutNotificationArea();
    if (notification_) {
        notification_->OnBarMoved();
    }
    Redraw();
    // Le changement de zone de travail fait souvent réapparaître la barre native.
    native_taskbar::EnforceHidden();
    StartEnforcing();
}

bool BarWindow::ReserveWorkArea() noexcept {
    if (!window_ || !config_) {
        return false;
    }
    if (!appBar_.registered() && !appBar_.Register(window_, kAppBarMessage)) {
        return false;
    }
    const HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        return false;
    }
    // Le DPI se lit sur la fenêtre : elle doit être sur l'écran visé. On ne la
    // déplace que si nécessaire, sinon elle sauterait à l'écran un instant.
    if (!IsWindowVisible(window_) ||
        MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST) != monitor) {
        SetWindowPos(window_, nullptr, info.rcMonitor.left, info.rcMonitor.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    const Rect screen{info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right,
                      info.rcMonitor.bottom};
    const Rect bar = appBar_.Reserve(screen, ScaleDip(config_->config().barHeight, Dpi()));
    SetWindowPos(window_, belowFullscreen_ ? HWND_BOTTOM : HWND_TOPMOST, bar.left, bar.top,
                 bar.right - bar.left, bar.bottom - bar.top, SWP_NOACTIVATE);
    return true;
}

void BarWindow::Redraw() noexcept {
    RECT client{};
    if (!window_ || !config_ || !GetClientRect(window_, &client)) {
        return;
    }
    try {
        BarVisual visual;
        visual.dpi = Dpi();
        visual.colorization = GlassColor();
        visual.strength = static_cast<float>(config_->config().barOpacity) / 100.0f;
        RECT window{};
        if (config_->config().blur && wallpaper_ && GetWindowRect(window_, &window)) {
            visual.wallpaper = behind_ ? behind_.get() : wallpaper_.get();
            visual.barLeft = window.left;
            visual.barTop = window.top;
            visual.blurSigma = static_cast<float>(BlurSigma());
        }
        visual.startZoneWidth = StartZoneWidth();
        visual.startImage = startImage_;
        visual.orbHover = orbHoverFade_.value;
        visual.orbPress = orbPressFade_.value;
        visual.orb = orbPressed_ && orbHover_ ? OrbState::Pressed
                     : orbHover_              ? OrbState::Hover
                                              : OrbState::Normal;
        visual.iconSize = IconSize();
        if (list_) {
            const std::vector<Rect> rects = ButtonRects();
            const auto now = std::chrono::steady_clock::now();
            std::optional<ButtonVisual> dragged;
            for (std::size_t i = 0; i < rects.size(); ++i) {
                const BarButton& source = list_->buttons()[i];
                const std::uint64_t id = source.model.id;
                const bool isDragged = drag_.moving && !source.closing && id == drag_.id;
                const int left =
                    isDragged ? drag_.left
                              : rects[i].left + static_cast<int>(std::lround(source.slide));

                ButtonVisual button;
                button.bounds = {left, rects[i].top, left + rects[i].right - rects[i].left,
                                 rects[i].bottom};
                button.icon = source.icon;
                button.running = !source.model.windows.empty() || source.closing;
                button.windows = static_cast<int>(source.model.windows.size());
                if (config_->config().labels && !source.model.windows.empty()) {
                    button.label = source.title;
                }
                const auto& windows = source.model.windows;
                button.active =
                    !source.closing &&
                    std::find(windows.begin(), windows.end(),
                              ToWindowId(list_->activeWindow())) != windows.end();
                button.hover = source.hover.value;
                button.cursorX = static_cast<float>(cursorX_);
                button.pressed =
                    !source.closing && id == pressedButton_ && id == hoverButton_;
                if (source.attentionSince) {
                    const std::chrono::duration<float, std::milli> since =
                        now - *source.attentionSince;
                    button.attention = AttentionLevel(since.count());
                }
                if (isDragged) {
                    dragged = std::move(button);
                } else {
                    visual.buttons.push_back(std::move(button));
                }
            }
            if (dragged) {
                visual.buttons.push_back(std::move(*dragged));  // au-dessus des autres
            }
        }
        if (notification_) {
            visual.notification = notification_->Visual();
            renderer_.Draw(window_, client.right, client.bottom, visual,
                           notification_->text());
        }
    } catch (...) {
        // Manque de mémoire : on garde l'image précédente.
    }
}

int BarWindow::Dpi() const noexcept { return static_cast<int>(GetDpiForWindow(window_)); }

int BarWindow::IconSize() const noexcept {
    const Config& config = config_->config();
    return ScaleDip(config.labels ? std::min(config.iconSize, kLabelIconSizeDip)
                                  : config.iconSize,
                    Dpi());
}

int BarWindow::StartZoneWidth() const noexcept {
    return ScaleDip(config_->config().startZoneWidth, Dpi());
}

std::vector<Rect> BarWindow::ButtonRects() const {
    RECT client{};
    if (!list_ || !GetClientRect(window_, &client)) {
        return {};
    }
    const int dpi = Dpi();
    const Config& config = config_->config();
    const int iconWidth =
        ScaleDip(config.iconSize + kButtonWidthDip - kIconSizeDip, dpi);
    const int compact = ScaleDip(kLabelIconSizeDip + 16, dpi);
    std::vector<ButtonSize> sizes;
    sizes.reserve(list_->buttons().size());
    for (const BarButton& button : list_->buttons()) {
        ButtonSize size{button.presence.value, iconWidth, iconWidth};
        if (config.labels) {
            // Une épingle non lancée n'a que son icône.
            const bool running = !button.model.windows.empty();
            size.preferred = running ? ScaleDip(kLabelButtonWidthDip, dpi) : compact;
            size.minimum = compact;
        }
        sizes.push_back(size);
    }
    const int right = notification_ ? notification_->left() : client.right;
    return LayoutButtons(StartZoneWidth(), right, client.bottom, sizes,
                         ScaleDip(kButtonGapDip, dpi));
}

std::uint64_t BarWindow::ButtonAt(int x, int y) const noexcept {
    try {
        const auto index = HitTest(ButtonRects(), x, y);
        if (!index || list_->buttons()[*index].closing) {
            return 0;
        }
        return list_->buttons()[*index].model.id;
    } catch (...) {
        return 0;
    }
}

bool BarWindow::IsInStartZone(int x, int y) const noexcept {
    RECT client{};
    return GetClientRect(window_, &client) && x >= 0 && y >= 0 && y < client.bottom &&
           x < StartZoneWidth();
}

void BarWindow::RefreshButtons() noexcept {
    // L'interrogation d'une autre fenêtre peut laisser entrer d'autres messages.
    if (!active_ || !list_ || listBusy_) {
        return;
    }
    listBusy_ = true;
    try {
        bool changed = list_->Refresh(IconSize());
        changed = list_->UpdateActive(GetForegroundWindow()) || changed;
        if (config_->config().labels) {
            changed = list_->RefreshTitles() || changed;
        }
        if (changed) {
            // Un bouton a pu apparaître sous le curseur immobile.
            list_->SetHover(drag_.moving ? 0 : hoverButton_);
            StartAnimating();
            Redraw();
        }
    } catch (...) {
        // Nouvel essai au prochain balayage.
    }
    listBusy_ = false;
    if (flyout_) {
        flyout_->Sync();
    }
}

void BarWindow::OnShellHook(WPARAM code, HWND target) noexcept {
    if (!active_ || !list_) {
        return;
    }
    switch (code) {
        case HSHELL_WINDOWCREATED:
        case HSHELL_WINDOWDESTROYED:
        case HSHELL_WINDOWACTIVATED:
        case HSHELL_RUDEAPPACTIVATED:
            UpdateFullscreenLayer();
            KeepOnTop();
            RefreshButtons();
            // Le bouton de langue suit la fenêtre active.
            if (notification_ && notification_->RefreshLanguage()) {
                LayoutNotificationArea();
                Redraw();
            }
            break;
        case HSHELL_LANGUAGE:
            if (notification_ && notification_->RefreshLanguage()) {
                LayoutNotificationArea();
                Redraw();
            }
            break;
        case HSHELL_REDRAW:
            if (listBusy_) {
                break;
            }
            listBusy_ = true;
            try {
                bool changed = list_->RefreshIcon(target, IconSize());
                if (config_->config().labels) {
                    changed = list_->RefreshTitles() || changed;
                }
                if (changed) {
                    Redraw();
                }
            } catch (...) {
            }
            listBusy_ = false;
            break;
        case HSHELL_FLASH:
            try {
                if (list_->RequestAttention(target, std::chrono::steady_clock::now())) {
                    StartAnimating();
                    Redraw();
                }
            } catch (...) {
            }
            break;
        default:
            break;
    }
}

void BarWindow::SetButtonState(std::uint64_t hover, std::uint64_t pressed) noexcept {
    if (hover != hoverButton_ || pressed != pressedButton_) {
        hoverButton_ = hover;
        pressedButton_ = pressed;
        if (list_) {
            list_->SetHover(drag_.moving ? 0 : hover);
            StartAnimating();
        }
        if (flyout_ && !drag_.moving) {
            flyout_->Hover(hover);
        }
        UpdateButtonTip();
        StartAnimating();
    }
}

void BarWindow::UpdateButtonTip() noexcept {
    std::uint64_t key = 0;
    std::wstring text;
    RECT button{};
    if (hoverButton_ != 0 && pressedButton_ == 0 && !drag_.moving && list_) {
        try {
            const std::vector<Rect> rects = ButtonRects();
            for (std::size_t i = 0; i < rects.size() && i < list_->buttons().size(); ++i) {
                const BarButton& candidate = list_->buttons()[i];
                if (candidate.model.id == hoverButton_ && candidate.model.windows.empty() &&
                    candidate.model.pin) {
                    key = candidate.model.id;
                    text = AppName(*candidate.model.pin);
                    POINT topLeft{rects[i].left, rects[i].top};
                    POINT bottomRight{rects[i].right, rects[i].bottom};
                    ClientToScreen(window_, &topLeft);
                    ClientToScreen(window_, &bottomRight);
                    button = {topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
                }
            }
        } catch (...) {
            key = 0;
        }
    }
    RECT bar{};
    GetWindowRect(window_, &bar);
    tip_.Point(key, text, button, bar.top);
}

void BarWindow::SetOrbState(bool hover, bool pressed) noexcept {
    if (hover != orbHover_ || pressed != orbPressed_) {
        orbHover_ = hover;
        orbPressed_ = pressed;
        orbHoverFade_.target = hover ? 1.0f : 0.0f;
        orbPressFade_.target = hover && pressed ? 1.0f : 0.0f;
        StartAnimating();
    }
}

void BarWindow::StartAnimating() noexcept {
    if (!active_) {
        return;
    }
    if (!animating_) {
        animating_ = true;
        lastFrame_ = std::chrono::steady_clock::now();
    } else if (!slowFrames_) {
        return;  // la boucle rapide tourne déjà
    }
    slowFrames_ = false;
    SetTimer(window_, kFrameTimerId, kFrameIntervalMs, nullptr);
}

void BarWindow::OnFrame() noexcept {
    const auto now = std::chrono::steady_clock::now();
    const std::chrono::duration<float, std::milli> elapsed = now - lastFrame_;
    lastFrame_ = now;
    FrameNeed need = FrameNeed::None;
    try {
        // Pendant une relecture des fenêtres, la liste ne doit pas changer.
        if (list_) {
            need = listBusy_ ? FrameNeed::Smooth : list_->Animate(elapsed.count(), now);
        }
    } catch (...) {
    }
    if (orbHoverFade_.moving() || orbPressFade_.moving()) {
        orbHoverFade_.Step(elapsed.count(), kOrbHoverInMs, kOrbHoverOutMs);
        orbPressFade_.Step(elapsed.count(), kOrbPressInMs, kOrbPressOutMs);
        need = FrameNeed::Smooth;
    }
    if (need == FrameNeed::None) {
        KillTimer(window_, kFrameTimerId);
        animating_ = false;
    } else if ((need == FrameNeed::Slow) != slowFrames_) {
        slowFrames_ = need == FrameNeed::Slow;
        SetTimer(window_, kFrameTimerId,
                 slowFrames_ ? kSlowFrameIntervalMs : kFrameIntervalMs, nullptr);
    }
    Redraw();
}

void BarWindow::RefreshColorization() noexcept {
    if (const auto color = QueryGlassColor()) {
        systemColor_ = *color;
    }
    UpdateFlyoutStyle();
}

void BarWindow::ApplyBackdrop() noexcept {
    // Flou calculé sur le fond d'écran ; s'il est illisible, flou de Windows ;
    // sans flou disponible, la barre reste simplement transparente.
    if (config_->config().blur && !wallpaper_) {
        EnableBlurBehind(window_);
    } else {
        DisableBlurBehind(window_);
    }
}

bool BarWindow::RefreshStartImage() noexcept {
    if (!config_) {
        return false;
    }
    if (!config_->config().openShellButton) {
        startImageKey_.clear();
        const bool had = startImage_ != nullptr;
        startImage_.reset();
        return had;
    }
    std::wstring key;
    try {
        key = OpenShellButtonFingerprint();
    } catch (...) {
        return false;
    }
    if (key == startImageKey_) {
        return false;
    }
    startImageKey_ = std::move(key);
    startImage_ = LoadOpenShellButton();
    return true;
}

std::vector<HWND> BarWindow::WindowsBehindBar(const Rect& bar) const {
    struct Search {
        Rect bar;
        DWORD self;
        std::vector<HWND> found;
    } search{bar, GetCurrentProcessId(), {}};
    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            auto& s = *reinterpret_cast<Search*>(parameter);
            if (!IsWindowVisible(window) || IsIconic(window)) {
                return TRUE;
            }
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
            BOOL cloaked = FALSE;
            DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
            if (process == s.self || cloaked || (style & WS_EX_TRANSPARENT) != 0) {
                return TRUE;
            }
            wchar_t name[32] = {};
            GetClassNameW(window, name, static_cast<int>(std::size(name)));
            if (lstrcmpW(name, L"Progman") == 0 || lstrcmpW(name, L"WorkerW") == 0) {
                return TRUE;
            }
            // Bords visibles : le rectangle d'une fenêtre agrandie déborde de ses
            // bordures invisibles sous la barre.
            RECT rect{};
            if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect,
                                             sizeof(rect))) &&
                !GetWindowRect(window, &rect)) {
                return TRUE;
            }
            const Rect overlap = Intersect({rect.left, rect.top, rect.right, rect.bottom}, s.bar);
            if (overlap.right > overlap.left) {
                try {
                    s.found.push_back(window);  // EnumWindows va du haut vers le bas
                } catch (...) {
                    return FALSE;
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

bool BarWindow::RefreshBehind(bool enumerate) noexcept {
    static std::uint64_t nextId = 0x2000000000000000ull;  // à part des autres images
    const Config* config = config_ ? &config_->config() : nullptr;
    RECT window{};
    const bool wanted = active_ && !nativeWanted_ && config && config->blur &&
                        !belowFullscreen_ && wallpaper_ && GetWindowRect(window_, &window);
    const Rect bar{window.left, window.top, window.right, window.bottom};
    std::vector<HWND> windows;
    if (wanted) {
        try {
            if (enumerate) {
                // Parcourir toutes les fenêtres coûte : pas à chaque image.
                behindWindows_ = WindowsBehindBar(bar);
            } else {
                std::erase_if(behindWindows_, [](HWND w) {
                    return !IsWindow(w) || !IsWindowVisible(w) || IsIconic(w);
                });
            }
            windows = behindWindows_;
        } catch (...) {
        }
    } else {
        behindWindows_.clear();
    }
    const Rect area = BackdropArea();
    if (windows.empty() || area.right <= area.left) {
        capturer_.Stop();
        const bool had = behind_ != nullptr;
        behind_.reset();
        return had;
    }
    const bool changed = capturer_.Update(windows, area, AcquireSharedGraphics());
    if (!capturer_.available()) {
        const bool had = behind_ != nullptr;
        behind_.reset();  // capture impossible : le fond d'écran seul
        return had;
    }
    if (!changed && behind_ && behind_->area == area) {
        return false;
    }
    // Le fond d'écran de la zone, puis les fenêtres par-dessus.
    const WallpaperStrip& screen = *wallpaper_;
    const Rect part = Intersect(area, screen.area);
    if (part != area) {
        return false;
    }
    try {
        WallpaperStrip strip;
        strip.area = area;
        const std::size_t row = static_cast<std::size_t>(strip.width()) * 4;
        strip.pixels.resize(row * static_cast<std::size_t>(strip.height()));
        for (int y = 0; y < strip.height(); ++y) {
            std::memcpy(strip.pixels.data() + row * static_cast<std::size_t>(y),
                        screen.pixels.data() +
                            (static_cast<std::size_t>(area.top - screen.area.top + y) *
                                 static_cast<std::size_t>(screen.width()) +
                             static_cast<std::size_t>(area.left - screen.area.left)) *
                                4,
                        row);
        }
        capturer_.Compose(strip);
        strip.id = nextId++;
        behind_ = std::make_shared<const WallpaperStrip>(std::move(strip));
        ++behindFrames_;
    } catch (...) {
        return false;
    }
    return true;
}

double BarWindow::RefreshRate() const noexcept {
    // Fréquence de l'écran de la barre, réglée dans les paramètres d'affichage.
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY), &info) &&
        EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) &&
        mode.dmDisplayFrequency > 1) {
        return std::min(static_cast<double>(mode.dmDisplayFrequency), 500.0);
    }
    return 60.0;  // 0 ou 1 : « valeur par défaut du matériel »
}

void BarWindow::OnBehindTimer() noexcept {
    // Recherche des fenêtres sous la barre ; entre deux, le rythme de l'écran
    // reprend leurs images.
    const bool changed = RefreshBehind(true);
    if (behind_) {
        behindPacer_.Start(window_, kBehindFrameMessage, RefreshRate());
    }
    if (changed) {
        Redraw();
    }
}

void BarWindow::OnBehindFrame() noexcept {
    behindPacer_.Acknowledge();
    const bool changed = RefreshBehind(false);
    if (!behind_) {
        behindPacer_.Stop();  // plus de fenêtre dessous : détection lente
    }
    if (changed) {
        Redraw();
    }
}

int BarWindow::BlurSigma() const noexcept {
    return ScaleDip(config_->config().blurRadius, Dpi());
}

Rect BarWindow::BackdropArea(Rect* monitor) const noexcept {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    RECT window{};
    if (!GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY), &info) ||
        !GetWindowRect(window_, &window)) {
        return {};
    }
    const Rect screen{info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right,
                      info.rcMonitor.bottom};
    if (monitor) {
        *monitor = screen;
    }
    const int margin = 3 * BlurSigma() + 2;
    return Intersect({window.left, window.top - margin, window.right, window.bottom}, screen);
}

bool BarWindow::RefreshWallpaper() noexcept {
    if (!window_ || !config_) {
        return false;
    }
    const bool had = wallpaper_ != nullptr;
    if (!config_->config().blur) {
        wallpaperKey_.clear();
        wallpaper_.reset();
        if (had) {
            UpdateFlyoutStyle();
        }
        return had;
    }
    Rect screen;
    const Rect area = BackdropArea(&screen);
    if (area.right <= area.left) {
        return false;
    }
    std::wstring key;
    try {
        key = WallpaperFingerprint();
        for (const int value : {screen.left, screen.top, screen.right, screen.bottom, area.left,
                                area.top, area.right, area.bottom}) {
            key += L"|" + std::to_wstring(value);
        }
    } catch (...) {
        return false;
    }
    if (key == wallpaperKey_) {
        return false;
    }
    wallpaperKey_ = std::move(key);
    // Seule la bande utile à la barre : l'écran entier coûterait 8 Mo.
    wallpaper_.reset();
    try {
        if (std::optional<WallpaperStrip> strip = ReadWallpaper(screen, area)) {
            wallpaper_ = std::make_shared<const WallpaperStrip>(std::move(*strip));
        }
    } catch (...) {
    }
    if (had != (wallpaper_ != nullptr)) {
        ApplyBackdrop();
    }
    UpdateFlyoutStyle();
    return true;
}

std::uint32_t BarWindow::GlassColor() const noexcept {
    const Config& config = config_->config();
    if (config.openShellColor) {
        return openShellColor_.value_or(systemColor_);
    }
    return config.color ? 0xFF000000u | *config.color : systemColor_;
}

bool BarWindow::RefreshOpenShellColor() noexcept {
    const std::optional<std::uint32_t> color =
        config_ && config_->config().openShellColor ? ReadOpenShellMenuColor() : std::nullopt;
    if (color == openShellColor_) {
        return false;
    }
    openShellColor_ = color;
    return true;
}

void BarWindow::UpdateFlyoutStyle() noexcept {
    if (!flyout_ || !config_) {
        return;
    }
    // Même fond que la barre (voir Redraw et ApplyBackdrop).
    const Config& config = config_->config();
    FlyoutStyle style;
    style.colorization = GlassColor();
    style.enabled = config.thumbnails;
    style.peek = config.aeroPeek;
    style.strength = static_cast<float>(config.barOpacity) / 100.0f;
    if (config.blur) {
        style.computedBlur = true;
        style.wallpaper = wallpaper_;
        style.blurSigma = static_cast<float>(BlurSigma());
    }
    flyout_->SetStyle(style);
}

std::optional<FlyoutSource> BarWindow::FlyoutSourceFor(std::uint64_t id) const {
    if (!active_ || !list_) {
        return std::nullopt;
    }
    const std::vector<Rect> rects = ButtonRects();
    std::optional<FlyoutSource> source;
    std::vector<HWND> all;
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const BarButton& button = list_->buttons()[i];
        if (button.closing) {
            continue;
        }
        for (const WindowId window : button.model.windows) {
            all.push_back(ToWindow(window));
        }
        if (button.model.id == id && !button.model.windows.empty()) {
            source.emplace();
            for (const WindowId window : button.model.windows) {
                source->windows.push_back(ToWindow(window));
            }
            POINT anchor{(rects[i].left + rects[i].right) / 2, 0};
            ClientToScreen(window_, &anchor);
            source->anchorX = anchor.x;
            source->barTop = anchor.y;
        }
    }
    if (source) {
        source->active = list_->activeWindow();
        source->allWindows = std::move(all);
    }
    return source;
}

void BarWindow::ApplyConfig(const Config& previous) noexcept {
    const Config& config = config_->config();
    try {
        if (config.barHeight != previous.barHeight) {
            Reposition();
        }
        const ListGuard guard(listBusy_);
        if (IconSize() != iconPixels_) {
            iconPixels_ = IconSize();
            list_->ReloadIcons(iconPixels_);
        }
        if (config.pins != previous.pins && config.pins != list_->Pins()) {
            list_->SetPins(config.pins, IconSize());
        }
    } catch (...) {
    }
    if (config.openShellButton != previous.openShellButton) {
        RefreshStartImage();
    }
    RefreshOpenShellColor();
    if (config.blur != previous.blur || config.blurRadius != previous.blurRadius) {
        RefreshWallpaper();
        ApplyBackdrop();
    }
    UpdateFlyoutStyle();
    ApplyNotificationConfig();
    LayoutNotificationArea();
    RefreshButtons();
    StartAnimating();
    Redraw();
}

void BarWindow::ReloadConfig() noexcept {
    if (!active_ || !config_ || listBusy_ || drag_.moving) {
        return;
    }
    try {
        const Config previous = config_->config();
        if (config_->Reload()) {
            ApplyConfig(previous);
        }
    } catch (...) {
    }
}

void BarWindow::SavePins(const std::vector<Pin>& pins) noexcept {
    bool saved = false;
    try {
        saved = config_->SavePins(pins);
    } catch (...) {
    }
    if (!saved) {
        MessageBoxW(nullptr,
                    L"Les épingles n'ont pas été enregistrées : config.json est "
                    L"invalide ou ne peut pas être écrit.",
                    L"7taskbar", MB_ICONWARNING | MB_OK);
    }
}

// --- Souris et glissement ---

void BarWindow::OnMouseMove(int x, int y) noexcept {
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
    TrackMouseEvent(&track);
    const bool moved = cursorX_ != x;
    cursorX_ = x;

    if (pressedButton_ != 0 && !drag_.moving &&
        std::abs(x - drag_.startX) > ScaleDip(kDragThresholdDip, Dpi())) {
        drag_.moving = true;
        if (flyout_) {
            flyout_->Dismiss(drag_.id);
        }
        if (list_) {
            list_->SetHover(0);
        }
        StartAnimating();
    }
    if (drag_.moving) {
        UpdateDrag(x);
        return;
    }

    SetOrbState(IsInStartZone(x, y), orbPressed_);
    if (notification_) {
        notification_->OnMouseMove(x, y);
    }
    const std::uint64_t under = ButtonAt(x, y);
    if (under != 0 && under == hoverButton_ && moved) {
        StartAnimating();  // le halo suit le curseur, à la prochaine image
    }
    SetButtonState(under, pressedButton_);
}

void BarWindow::OnLeftDown(int x, int y) noexcept {
    if (IsInStartZone(x, y)) {
        if (flyout_) {
            flyout_->Dismiss();
        }
        SetCapture(window_);
        SetOrbState(true, true);
        return;
    }
    const std::uint64_t id = ButtonAt(x, y);
    if (id == 0) {
        return;
    }
    try {
        const std::vector<Rect> rects = ButtonRects();
        const auto index = HitTest(rects, x, y);
        if (!index) {
            return;
        }
        drag_ = {id, x, x - rects[*index].left, rects[*index].left, false, false};
    } catch (...) {
        return;
    }
    SetCapture(window_);
    SetButtonState(id, id);
}

void BarWindow::UpdateDrag(int x) noexcept {
    if (!list_ || listBusy_) {
        return;
    }
    try {
        const std::vector<Rect> rects = ButtonRects();
        const auto& buttons = list_->buttons();
        std::size_t from = buttons.size();
        for (std::size_t i = 0; i < buttons.size(); ++i) {
            if (!buttons[i].closing && buttons[i].model.id == drag_.id) {
                from = i;
            }
        }
        if (from == buttons.size()) {
            EndDrag();  // le bouton a disparu pendant le glissement
            ReleaseCapture();
            return;
        }
        // Le bouton reste parmi ceux de sa sorte : les épingles devant, les
        // autres derrière.
        std::vector<bool> pinned;
        for (const BarButton& button : buttons) {
            pinned.push_back(button.model.pin.has_value());
        }
        const auto [low, high] = SameKindRange(pinned, from);
        const int width = rects[from].right - rects[from].left;
        const int minimum = std::max(StartZoneWidth(), rects[low].left);
        drag_.left = std::clamp(x - drag_.grab, minimum,
                                std::max(minimum, rects[high].right - width));
        const std::size_t to =
            std::clamp(DropIndex(rects, drag_.left + width / 2), low, high);
        if (to != from && !buttons[to].closing) {
            // Les voisins glissent depuis leur ancienne place.
            const auto before = ButtonLefts();
            list_->Move(from, to);
            drag_.reordered = true;
            SlideFrom(before, drag_.id);
        }
        StartAnimating();
    } catch (...) {
    }
}

std::vector<std::pair<std::uint64_t, int>> BarWindow::ButtonLefts() const {
    std::vector<std::pair<std::uint64_t, int>> lefts;
    if (!list_) {
        return lefts;
    }
    const std::vector<Rect> rects = ButtonRects();
    const auto& buttons = list_->buttons();
    for (std::size_t i = 0; i < rects.size() && i < buttons.size(); ++i) {
        if (!buttons[i].closing) {
            lefts.emplace_back(buttons[i].model.id, rects[i].left);
        }
    }
    return lefts;
}

void BarWindow::SlideFrom(const std::vector<std::pair<std::uint64_t, int>>& before,
                          std::uint64_t skip) {
    const std::vector<Rect> after = ButtonRects();
    for (std::size_t i = 0; i < after.size() && i < list_->buttons().size(); ++i) {
        const BarButton& current = list_->buttons()[i];
        if (current.closing || current.model.id == skip) {
            continue;
        }
        for (const auto& [oldId, oldLeft] : before) {
            if (oldId == current.model.id) {
                if (BarButton* button = list_->Find(oldId)) {
                    button->slide += static_cast<float>(oldLeft - after[i].left);
                }
            }
        }
    }
}

// Le bouton rejoint sa place ; le nouvel ordre des épingles est enregistré.
void BarWindow::EndDrag() noexcept {
    if (!drag_.moving) {
        drag_ = {};
        return;
    }
    const Drag finished = drag_;
    drag_ = {};
    try {
        const std::vector<Rect> rects = ButtonRects();
        for (std::size_t i = 0; i < rects.size(); ++i) {
            if (list_->buttons()[i].model.id == finished.id) {
                if (BarButton* button = list_->Find(finished.id)) {
                    button->slide = static_cast<float>(finished.left - rects[i].left);
                }
            }
        }
        StartAnimating();
        Redraw();
        if (finished.reordered) {
            const std::vector<Pin> pins = list_->Pins();
            if (pins != config_->config().pins) {
                SavePins(pins);
            }
        }
    } catch (...) {
    }
}

void BarWindow::OnLeftUp(int x, int y) noexcept {
    const bool orbClicked = orbPressed_ && IsInStartZone(x, y);
    // Un clic compte s'il se termine sur le bouton où il a commencé.
    const std::uint64_t pressed = pressedButton_;
    const bool dragging = drag_.moving;
    const bool clicked = !dragging && pressed != 0 && ButtonAt(x, y) == pressed;
    EndDrag();
    if (orbPressed_ || pressed != 0) {
        ReleaseCapture();
    }
    if (orbClicked) {
        SendWindowsKey();
    } else if (clicked) {
        ClickButton(pressed, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
    }
}

// --- Actions ---

POINT BarWindow::MenuAnchor(std::uint64_t id) const noexcept {
    POINT point{0, 0};
    try {
        const std::vector<Rect> rects = ButtonRects();
        for (std::size_t i = 0; i < rects.size(); ++i) {
            if (list_->buttons()[i].model.id == id) {
                point.x = rects[i].left;
            }
        }
    } catch (...) {
    }
    ClientToScreen(window_, &point);
    return point;
}

void BarWindow::LaunchNewInstance(std::uint64_t id) noexcept {
    try {
        const BarButton* button = list_ ? list_->Find(id) : nullptr;
        if (!button) {
            return;
        }
        Pin pin;
        if (button->model.pin) {
            pin = *button->model.pin;
        } else if (!button->model.windows.empty()) {
            pin = PinFromWindow(
                list_->IdentityOf(ToWindow(button->model.windows.front())));
        }
        LaunchPin(window_, pin);
    } catch (...) {
    }
}

void BarWindow::ClickButton(std::uint64_t id, bool newInstance) noexcept {
    if (!list_) {
        return;
    }
    // La barre ne prend pas le focus : le premier plan est inchangé.
    list_->UpdateActive(GetForegroundWindow());
    const BarButton* button = list_->Find(id);
    if (!button) {
        return;
    }
    if (!newInstance && button->model.windows.size() > 1) {
        // Plusieurs fenêtres : les miniatures, ou à défaut la liste des titres.
        if (!flyout_ || !flyout_->ShowNow(id)) {
            ShowWindowList(id);
        }
        return;
    }
    if (flyout_) {
        flyout_->Dismiss(id);
    }
    if (newInstance || button->model.windows.empty()) {
        LaunchNewInstance(id);
    } else {
        const HWND target = ToWindow(button->model.windows.front());
        // Ce clic vient de fermer un menu de Windows : la fenêtre a déjà repris le
        // premier plan, mais ne l'avait pas. Elle vient devant, sans être réduite.
        ClickTaskWindow(target, list_->activeWindow() == target &&
                                    closedMenu_ == NativeSurface::None);
    }
}

// Quand les miniatures sont désactivées ou ne tiennent pas à l'écran.
void BarWindow::ShowWindowList(std::uint64_t id) noexcept {
    try {
        const BarButton* button = list_->Find(id);
        if (!button) {
            return;
        }
        const std::vector<WindowId> windows = button->model.windows;
        std::vector<MenuItem> items;
        for (std::size_t i = 0; i < windows.size(); ++i) {
            const HWND target = ToWindow(windows[i]);
            items.push_back({kMenuFirstWindow + static_cast<UINT>(i),
                             MenuLabel(WindowTitle(target)),
                             target == list_->activeWindow()});
        }
        const UINT choice = ShowPopupMenu(window_, MenuAnchor(id), items);
        if (choice >= kMenuFirstWindow && choice - kMenuFirstWindow < windows.size()) {
            ClickTaskWindow(ToWindow(windows[choice - kMenuFirstWindow]), false);
        }
    } catch (...) {
    }
}

void BarWindow::ShowButtonMenu(std::uint64_t id) noexcept {
    tip_.Hide();
    try {
        const BarButton* button = list_ ? list_->Find(id) : nullptr;
        if (!button) {
            return;
        }
        const std::vector<WindowId> windows = button->model.windows;
        const bool pinned = button->model.pin.has_value();
        const Pin pin = pinned ? *button->model.pin
                               : PinFromWindow(list_->IdentityOf(ToWindow(windows.front())));

        // Menu façon Windows 7 : nom de l'application (nouvelle instance),
        // épingle, réduire ou restaurer, fermer.
        std::vector<JumpMenuEntry> entries;
        if (pin.launchable()) {
            entries.push_back({kMenuNewInstance, AppName(pin), JumpGlyph::AppIcon, button->icon});
            entries.push_back({kMenuTogglePin,
                               pinned ? L"Désépingler de la barre des tâches"
                                      : L"Épingler à la barre des tâches",
                               pinned ? JumpGlyph::Unpin : JumpGlyph::Pin, nullptr});
        }
        if (!windows.empty()) {
            if (windows.size() == 1) {
                if (IsIconic(ToWindow(windows.front()))) {
                    entries.push_back({kMenuRestore, L"Restaurer", JumpGlyph::Restore, nullptr});
                } else {
                    entries.push_back({kMenuMinimize, L"Réduire", JumpGlyph::Minimize, nullptr});
                }
            }
            entries.push_back({kMenuClose,
                               windows.size() == 1 ? L"Fermer la fenêtre"
                                                   : L"Fermer toutes les fenêtres",
                               JumpGlyph::Close, nullptr});
        }

        Rect buttonRect;
        const std::vector<Rect> rects = ButtonRects();
        for (std::size_t i = 0; i < rects.size() && i < list_->buttons().size(); ++i) {
            if (list_->buttons()[i].model.id == id) {
                buttonRect = rects[i];
            }
        }
        POINT topLeft{buttonRect.left, buttonRect.top};
        POINT bottomRight{buttonRect.right, buttonRect.bottom};
        ClientToScreen(window_, &topLeft);
        ClientToScreen(window_, &bottomRight);
        RECT bar{};
        GetWindowRect(window_, &bar);

        switch (ShowJumpMenu(window_, {topLeft.x, topLeft.y, bottomRight.x, bottomRight.y},
                             bar.top, entries, GlassColor())) {
            case kMenuNewInstance:
                LaunchNewInstance(id);
                break;
            case kMenuTogglePin: {
                if (listBusy_) {
                    break;
                }
                std::vector<Pin> pins;
                {
                    const ListGuard guard(listBusy_);
                    // Le bouton peut changer de place (épingles d'abord) : il y
                    // glisse, ses voisins aussi.
                    const auto before = ButtonLefts();
                    pins = list_->TogglePin(id, IconSize());
                    SlideFrom(before, 0);
                }
                SavePins(pins);
                StartAnimating();
                Redraw();
                RefreshButtons();
                break;
            }
            case kMenuRestore:
                ClickTaskWindow(ToWindow(windows.front()), false);
                break;
            case kMenuMinimize:
                MinimizeWindow(ToWindow(windows.front()));
                break;
            case kMenuClose:
                for (const WindowId window : windows) {
                    CloseTaskWindow(ToWindow(window));
                }
                break;
            default:
                break;
        }
    } catch (...) {
    }
}

void BarWindow::ImportWindowsPins() noexcept {
    try {
        std::vector<Pin> pins = list_->Pins();
        std::size_t added = 0;
        for (Pin& pin : ReadWindowsPins()) {
            const bool present =
                std::any_of(pins.begin(), pins.end(), [&pin](const Pin& existing) {
                    return PinMatches(existing, PinApp(pin)) &&
                           EqualsNoCase(existing.arguments, pin.arguments);
                });
            if (!present) {
                pins.push_back(std::move(pin));
                ++added;
            }
        }
        if (added > 0 && !listBusy_) {
            {
                const ListGuard guard(listBusy_);
                list_->SetPins(pins, IconSize());
            }
            SavePins(list_->Pins());
            StartAnimating();
            RefreshButtons();
            Redraw();
        } else if (added == 0) {
            MessageBoxW(nullptr, L"Aucune nouvelle épingle à importer.", L"7taskbar",
                        MB_ICONINFORMATION | MB_OK);
        }
    } catch (...) {
    }
}

void BarWindow::OpenSettings() noexcept {
    if (!active_ || !config_) {
        return;
    }
    settings_.Show(reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(window_, GWLP_HINSTANCE)),
                   config_->config(), [this](const Config& settings) {
                       // Enregistré, puis appliqué tout de suite (sans attendre la
                       // relecture du fichier).
                       if (!config_->SaveSettings(settings)) {
                           return false;
                       }
                       ReloadConfig();
                       return true;
                   });
}

void BarWindow::ShowBarMenu(POINT screenPoint) noexcept {
    try {
        const std::vector<MenuItem> items{
            {kMenuSettings, L"Paramètres…"},
            {kMenuImportPins, L"Importer les épingles de Windows"},
            {kMenuOpenConfig, L"Ouvrir config.json"},
            {kMenuStartup, L"Démarrer avec Windows", startup::IsEnabled()},
            {kMenuNone, L""},
            {kMenuQuit, L"Quitter 7taskbar\tCtrl+Alt+Maj+Q"},
        };
        switch (ShowPopupMenu(window_, screenPoint, items)) {
            case kMenuSettings:
                OpenSettings();
                break;
            case kMenuImportPins:
                ImportWindowsPins();
                break;
            case kMenuOpenConfig:
                if (config_->EnsureExists()) {
                    const wchar_t* file = config_->path().c_str();
                    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(
                        window_, L"open", file, nullptr, nullptr, SW_SHOWNORMAL));
                    if (result <= 32) {  // aucune application associée à .json
                        const std::wstring quoted = L"\"" + config_->path().wstring() + L"\"";
                        ShellExecuteW(window_, L"open", L"notepad.exe", quoted.c_str(),
                                      nullptr, SW_SHOWNORMAL);
                    }
                }
                break;
            case kMenuStartup:
                if (!startup::SetEnabled(!startup::IsEnabled())) {
                    MessageBoxW(nullptr,
                                L"Le démarrage avec Windows n'a pas pu être modifié.",
                                L"7taskbar", MB_ICONWARNING | MB_OK);
                }
                break;
            case kMenuQuit:
                PostMessageW(window_, WM_CLOSE, 0, 0);
                break;
            default:
                break;
        }
    } catch (...) {
    }
}

void BarWindow::OnExplorerRestarted() noexcept {
    if (!active_) {
        return;
    }
    if (notification_) {
        notification_->EndReveal();  // la nôtre reprend sa place avec le nouvel Explorateur
    }
    FinishNativeWork();
    appBar_.Forget();
    native_taskbar::Hide();
    knownNative_ = native_taskbar::FindNative();
    appBar_.Register(window_, kAppBarMessage);
    if (notification_ && config_ && config_->config().experimentalTrayHost) {
        notification_->RestartHost();
    }
    StartEnforcing();
    Reposition();
}

LRESULT BarWindow::HandleQuery(UINT message, std::size_t index) noexcept {
    if (!list_) {
        return 0;
    }
    std::size_t count = 0;
    std::size_t position = 0;
    const BarButton* found = nullptr;
    for (std::size_t i = 0; i < list_->buttons().size(); ++i) {
        if (!list_->buttons()[i].closing) {
            if (count == index) {
                found = &list_->buttons()[i];
                position = i;
            }
            ++count;
        }
    }
    if (message == kQueryButtonCountMessage) {
        return static_cast<LRESULT>(count);
    }
    if (!found) {
        return 0;
    }
    if (message == kQueryButtonWindowMessage) {
        return found->model.windows.empty()
                   ? 0
                   : static_cast<LRESULT>(found->model.windows.front());
    }
    if (message == kQueryButtonWindowCountMessage) {
        return static_cast<LRESULT>(found->model.windows.size());
    }
    try {
        const std::vector<Rect> rects = ButtonRects();
        return position < rects.size()
                   ? MAKELRESULT(rects[position].left, rects[position].right)
                   : 0;
    } catch (...) {
        return 0;
    }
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

// La barre ne prend pas le premier plan, sauf si un menu de Windows est ouvert : il
// resterait par-dessus celui qu'on ouvre ici, car il ne se ferme qu'en le perdant et
// refuse de le céder autrement qu'à un clic. Il est rendu aussitôt (OnButtonDown).
//
// Au clic, Windows choisit la fenêtre active avant d'envoyer le moindre message :
// WS_EX_NOACTIVATE doit donc être retiré dès le survol (vérifié).
void BarWindow::OnHover() noexcept {
    for (const int button : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) {
        if (GetAsyncKeyState(button) & 0x8000) {
            return;  // clic en cours
        }
    }
    const NativeSurface surface = NativeSurfaceOf(GetForegroundWindow());
    openMenu_ = active_ && (surface == NativeSurface::Bar || IsNativeMenu(surface))
                    ? surface
                    : NativeSurface::None;
    SetActivatable(openMenu_ != NativeSurface::None);
}

void BarWindow::OnButtonDown() noexcept {
    SetActivatable(false);
    closedMenu_ = GetForegroundWindow() == window_ ? openMenu_ : NativeSurface::None;
    openMenu_ = NativeSurface::None;
    if (notification_) {
        notification_->OnClickStart(closedMenu_);
        if (closedMenu_ != NativeSurface::None) {
            notification_->GiveForegroundBack();
        }
    }
}

void BarWindow::SetActivatable(bool activatable) noexcept {
    const LONG_PTR style = GetWindowLongPtrW(window_, GWL_EXSTYLE);
    const LONG_PTR wanted =
        activatable ? style & ~LONG_PTR{WS_EX_NOACTIVATE} : style | WS_EX_NOACTIVATE;
    if (wanted != style) {
        SetWindowLongPtrW(window_, GWL_EXSTYLE, wanted);
    }
}

LRESULT BarWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept {
    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        if (ownBroadcasts_ > 0) {
            --ownBroadcasts_;
            return 0;
        }
        if (!active_) {
            return 0;
        }
        // D'autres programmes diffusent aussi ce message. Seule une nouvelle
        // fenêtre de la barre de Windows signale un vrai redémarrage : sinon, tout
        // refaire ferait perdre des icônes hébergées.
        const HWND native = native_taskbar::FindNative();
        if (native && native == knownNative_) {
            WriteJournal(L"TaskbarCreated reçu, barre de Windows inchangée : ignoré");
            return 0;
        }
        WriteJournal(native ? L"TaskbarCreated reçu, nouvelle barre de Windows : "
                              L"l'Explorateur a redémarré"
                            : L"TaskbarCreated reçu, barre de Windows introuvable : "
                              L"traité comme un redémarrage");
        OnExplorerRestarted();
        return 0;
    }
    if (shellHookMessage_ != 0 && message == shellHookMessage_) {
        OnShellHook(wParam, reinterpret_cast<HWND>(lParam));
        return 0;
    }
    switch (message) {
        case kQueryButtonCountMessage:
        case kQueryButtonWindowMessage:
        case kQueryButtonWindowCountMessage:
        case kQueryButtonSpanMessage:
            return HandleQuery(message, static_cast<std::size_t>(wParam));
        case kShowSettingsMessage:
            OpenSettings();
            return 0;
        case kQueryBehindFramesMessage:
            return static_cast<LRESULT>(behindFrames_);
        case kQueryZoneCountMessage:
        case kQueryZoneItemMessage:
        case kQueryHostedCountMessage:
            return notification_
                       ? notification_->Query(message, static_cast<std::size_t>(wParam))
                       : -1;
        case WM_NOTIFY:
            if (LRESULT result = 0;
                notification_ &&
                notification_->OnNotify(reinterpret_cast<NMHDR*>(lParam), result)) {
                return result;
            }
            break;
        case kNativeAppliedMessage:
            OnNativeApplied(wParam != 0, lParam != 0);
            return 0;
        case kBehindFrameMessage:
            OnBehindFrame();
            return 0;
        case kAppBarMessage:
            if (wParam == ABN_POSCHANGED) {
                Reposition();
            } else if (wParam == ABN_FULLSCREENAPP) {
                fullScreenAppOpen_ = lParam != 0;
                UpdateFullscreenLayer();
            }
            return 0;
        case WM_MOUSEACTIVATE:
            return openMenu_ != NativeSurface::None ? MA_ACTIVATE : MA_NOACTIVATE;
        case WM_ACTIVATE:
            appBar_.NotifyActivate();
            break;
        case WM_WINDOWPOSCHANGED:
            appBar_.NotifyPositionChanged();
            break;
        case WM_SIZE:
            // Rétablie après une réduction (imposée par un autre programme), la
            // barre doit replacer sa zone de droite, calculée à la taille réduite.
            if (wParam != SIZE_MINIMIZED && active_) {
                LayoutNotificationArea();
                Redraw();
            }
            return 0;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            Reposition();
            return 0;
        case WM_SETTINGCHANGE:
            if (wParam == SPI_SETDESKWALLPAPER && active_ && RefreshWallpaper()) {
                Redraw();
            }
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
            if (wParam == kFullscreenTimerId) {
                UpdateFullscreenLayer();
            }
            if (wParam == kBehindTimerId) {
                OnBehindTimer();
                if (hovered_) {
                    OnHover();  // un menu s'est ouvert ou fermé, souris immobile
                }
            }
            if (wParam == kSweepTimerId) {
                UpdateFullscreenLayer();  // plein écran que Windows n'a pas signalé
                KeepOnTop();
                ReloadConfig();
                // Diaporama, image d'Open-Shell : changements sans notification.
                const bool wallpaper = RefreshWallpaper();
                if (RefreshOpenShellColor()) {
                    RefreshColorization();  // panneau des miniatures
                    ApplyNotificationConfig();
                    Redraw();
                }
                if (RefreshStartImage() || wallpaper) {
                    Redraw();
                }
                if (notification_ && active_ && notification_->Update()) {
                    LayoutNotificationArea();
                    Redraw();
                }
                RefreshButtons();
                if (notification_ && active_) {
                    notification_->RefreshWindowsAfterHostStart();
                }
            }
            if (notification_ && active_) {
                notification_->OnTimer(wParam);
            }
            if (wParam == kEnforceTimerId && active_) {
                if (!nativeWanted_) {
                    native_taskbar::EnforceHidden();
                }
                if (notification_) {
                    notification_->EnforceHost();
                }
                if (startupTicksLeft_ > 0 && --startupTicksLeft_ == 0) {
                    SetTimer(window_, kEnforceTimerId, kEnforceIntervalMs, nullptr);
                    // Pendant cette phase, l'hôte passe souvent sous la barre de
                    // Windows (DirectShellCall) : des icônes envoyées à ce moment
                    // sont parties chez elle. On les redemande une fois.
                    if (notification_) {
                        notification_->AskForIconsAgain();
                    }
                }
            }
            return 0;
        case WM_HOTKEY:
            if (wParam == static_cast<WPARAM>(kQuitHotKeyId)) {
                PostMessageW(window_, WM_CLOSE, 0, 0);
            }
            return 0;
        case WM_MOUSEMOVE:
            hovered_ = true;
            OnHover();
            OnMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_MOUSELEAVE:
            hovered_ = false;
            openMenu_ = NativeSurface::None;
            SetActivatable(false);
            if (notification_) {
                notification_->OnMouseLeave();
            }
            SetOrbState(false, orbPressed_);
            SetButtonState(0, pressedButton_);
            return 0;
        case WM_LBUTTONDOWN:
            OnButtonDown();
            if (InNotificationArea(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                if (flyout_) {
                    flyout_->Dismiss();
                }
                SetCapture(window_);
                notification_->OnMouseButton(message, GET_X_LPARAM(lParam),
                                             GET_Y_LPARAM(lParam));
                return 0;
            }
            OnLeftDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_LBUTTONUP:
            if (InNotificationArea(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)) &&
                pressedButton_ == 0 && !orbPressed_) {
                ReleaseCapture();
                notification_->OnMouseButton(message, GET_X_LPARAM(lParam),
                                             GET_Y_LPARAM(lParam));
                return 0;
            }
            OnLeftUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        case WM_MBUTTONDOWN:
            OnButtonDown();
            return 0;
        case WM_RBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            OnButtonDown();
            if (InNotificationArea(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                notification_->OnMouseButton(message, GET_X_LPARAM(lParam),
                                             GET_Y_LPARAM(lParam));
            } else if (message == WM_LBUTTONDBLCLK) {
                OnLeftDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            }
            return 0;
        case WM_MBUTTONUP:
            if (const std::uint64_t id =
                    ButtonAt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
                if (flyout_) {
                    flyout_->Dismiss(id);
                }
                LaunchNewInstance(id);
            }
            return 0;
        case WM_CAPTURECHANGED:
            EndDrag();
            SetOrbState(orbHover_, false);
            SetButtonState(hoverButton_, 0);
            return 0;
        case WM_RBUTTONUP: {
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            if (InNotificationArea(x, y)) {
                notification_->OnMouseButton(message, x, y);
                return 0;
            }
            if (flyout_) {
                flyout_->Dismiss(ButtonAt(x, y));
            }
            if (const std::uint64_t id = ButtonAt(x, y)) {
                ShowButtonMenu(id);
            } else {
                POINT point{x, y};
                ClientToScreen(window_, &point);
                ShowBarMenu(point);
            }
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
            flyout_.reset();
            if (notification_) {
                notification_->Shutdown();
            }
            // `list_` n'est pas libérée ici : ce message peut arriver pendant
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
