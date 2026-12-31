#include "ui/notification_area.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "core/geometry.h"
#include "shell/journal.h"
#include "shell/language.h"
#include "shell/native_surface.h"
#include "tray/notify_settings_reader.h"
#include "tray/tray_store.h"
#include "ui/maximized_refresh.h"
#include "ui/popup_menu.h"

#include <shellapi.h>

namespace seventaskbar {
namespace {

constexpr UINT_PTR kPeekTimerId = 20;
constexpr UINT_PTR kRevealTimerId = 21;
constexpr UINT_PTR kConnectingTimerId = 22;
// Contrôles des fenêtres déjà agrandies après un démarrage de l'hébergement, un par
// seconde. Plusieurs : pendant les 5 premières secondes, des questions posées à
// l'hôte arrivent encore à la barre de Windows (DirectShellCall).
constexpr int kWindowRefreshes = 8;
// Barre de Windows remontée : suivie de près tant qu'elle glisse, puis moins souvent.
constexpr UINT kRevealMovingMs = 15;
constexpr UINT kRevealRestMs = 40;
constexpr int kTooltipGapDip = 4;  // entre les infobulles et la barre
// Le réglage « affichée dans la barre » de Windows est relu au plus tard après.
constexpr ULONGLONG kNotifySettingsMaxAgeMs = 3000;

// Touche Windows + `key` : calendrier (N), réglages rapides (A), zone de
// notification (B).
void SendWindowsShortcut(WORD key) noexcept {
    INPUT inputs[4]{};
    for (INPUT& input : inputs) {
        input.type = INPUT_KEYBOARD;
    }
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1].ki.wVk = key;
    inputs[2].ki.wVk = key;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].ki.wVk = VK_LWIN;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, inputs, sizeof(INPUT));
}

}  // namespace

NotificationArea::~NotificationArea() {
    Shutdown();
    if (tooltip_) {
        DestroyWindow(tooltip_);
    }
}

bool NotificationArea::Create(HINSTANCE instance, Host host) {
    instance_ = instance;
    host_ = std::move(host);
    const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&controls);
    tooltip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                               WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0,
                               host_.window, nullptr, instance, nullptr);
    // Une largeur maximale est nécessaire pour que les retours à la ligne
    // des infobulles (nom du réseau, puis accès à Internet) soient appliqués.
    if (tooltip_) {
        SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, 600);
    }
    overflow_.Create(instance, [this](std::uint64_t key, UINT message, POINT anchor) {
        if (key == OverflowWindow::kNativeBarKey) {
            if (message == WM_LBUTTONUP) {
                RevealNative();
            }
            return;
        }
        // Le panneau reste ouvert (menu de l'icône compris) : seuls un clic sur
        // la flèche ou en dehors de lui le ferment.
        if (tray_) {
            tray_->SendMouse(key, message, anchor);
        }
    });
    // Ouverture et fermeture du panneau : la flèche change d'aspect.
    overflow_.SetVisibilityHandler([this] {
        if (host_.redraw) {
            host_.redraw();
        }
    });
    peek_.Create(instance);
    calendar_.Create(instance);
    hideButton_.Create(instance, [this] { HideNative(); });
    keeper_.Create(instance, [this] { HideNative(); });
    // L'indicateur du son suit la fenêtre du volume sans attendre sa relecture.
    volume_.Create(instance, [this](int volume, bool muted) {
        status_.volume = volume;
        status_.muted = muted;
        if (host_.redraw) {
            host_.redraw();
        }
    });
    clock_ = ReadClock();
    status_ = reader_.Read();
    AnimateConnecting();
    RefreshLanguage();
    return true;
}

void NotificationArea::TrackLastApp() noexcept {
    const HWND foreground = GetForegroundWindow();
    DWORD process = 0;
    if (foreground) {
        GetWindowThreadProcessId(foreground, &process);
    }
    if (foreground && process != GetCurrentProcessId() && !IsNativeWindow(foreground)) {
        lastApp_ = foreground;
    }
    if (lastApp_ && !IsWindow(lastApp_)) {
        lastApp_ = nullptr;
    }
}

void NotificationArea::GiveForegroundBack() noexcept {
    const bool usable = lastApp_ && IsWindowVisible(lastApp_) && !IsIconic(lastApp_);
    SetForegroundWindow(usable ? lastApp_ : GetShellWindow());
}

bool NotificationArea::RefreshLanguage() noexcept {
    try {
        TrackLastApp();
        const InputLanguage current = DescribeLayout(LayoutOf(lastApp_));
        if (current.abbreviation == language_ && current.name == languageName_) {
            return false;
        }
        language_ = current.abbreviation;
        languageName_ = current.name;
        return true;
    } catch (...) {
        return false;
    }
}

void NotificationArea::ShowLanguageMenu(const ZoneItem& item) noexcept {
    constexpr UINT kSettingsId = 1;
    constexpr UINT kFirstLanguageId = 100;
    try {
        const std::vector<InputLanguage> languages = InputLanguages();
        const HKL current = LayoutOf(lastApp_);
        std::vector<MenuItem> items;
        for (std::size_t i = 0; i < languages.size(); ++i) {
            const InputLanguage& language = languages[i];
            items.push_back({kFirstLanguageId + static_cast<UINT>(i),
                             MenuLabel(language.abbreviation + L"   " + language.name),
                             language.layout == current});
        }
        items.push_back({0, L""});
        items.push_back({kSettingsId, L"Préférences linguistiques..."});
        const HWND target = lastApp_;
        languageMenu_ = true;  // le bouton reste allumé, comme sous Windows 7
        if (host_.redraw) {
            host_.redraw();
        }
        const UINT choice = ShowPopupMenu(host_.window, ScreenAnchor(item), items);
        languageMenu_ = false;
        if (choice == kSettingsId) {
            ShellExecuteW(nullptr, L"open", L"ms-settings:regionlanguage", nullptr, nullptr,
                          SW_SHOWNORMAL);
        } else if (choice >= kFirstLanguageId &&
                   choice - kFirstLanguageId < languages.size()) {
            // La fenêtre reprend le premier plan, puis change de langue.
            if (target && IsWindow(target)) {
                SetForegroundWindow(target);
                RequestLayout(target, languages[choice - kFirstLanguageId].layout);
            }
        }
        if (host_.redraw) {
            host_.redraw();
        }
    } catch (...) {
        languageMenu_ = false;
    }
}

void NotificationArea::Shutdown() noexcept {
    overflow_.SetVisibilityHandler(nullptr);  // la barre se ferme : rien à redessiner
    PointPeek(false);
    peekIntent_.Dismiss();
    UpdatePeek();
    EndReveal();
    volume_.Hide();
    calendar_.Hide();
    if (connectingSince_ != 0) {
        connectingSince_ = 0;
        KillTimer(host_.window, kConnectingTimerId);
    }
    overflow_.Hide();
    wantHost_ = false;
    StopHost(L"barre fermée");
}

void NotificationArea::ApplyConfig(const Config& config,
                                   std::uint32_t colorization) noexcept {
    colorization_ = colorization;
    showSystemIcons_ = config.systemIcons;
    aeroPeek_ = config.aeroPeek;
    wantHost_ = config.experimentalTrayHost;
    if (wantHost_ && !tray_) {
        StartHost(L"option activée");
    } else if (!wantHost_ && tray_) {
        StopHost(L"option désactivée");
    }
}

bool NotificationArea::StartHost(std::wstring_view reason) noexcept {
    // Le démarrage interroge Windows, et des messages sont traités pendant cette
    // attente : l'un d'eux peut redemander un démarrage.
    if (startingHost_) {
        return false;
    }
    startingHost_ = true;
    const struct Leave {
        bool& flag;
        ~Leave() { flag = false; }
    } leave{startingHost_};
    try {
        std::vector<SavedTrayIcon> saved = LoadTrayIcons();
        const std::size_t savedCount = saved.size();
        auto host = std::make_shared<TrayHost>();
        if (!host->Start(instance_, BarRect(), [this] {
                RefreshHostIcons();
                if (host_.redraw) {
                    host_.redraw();
                }
            }, std::move(saved))) {
            // Une seule ligne par série d'échecs : les relances se répètent.
            if (!startFailing_) {
                startFailing_ = true;
                WriteJournal(std::wstring(L"Hébergement : échec du démarrage (") +
                             std::wstring(reason) +
                             (native_taskbar::FindNative()
                                  ? L", barre de Windows présente)"
                                  : L", barre de Windows introuvable)"));
            }
            return false;
        }
        if (!wantHost_) {
            return false;  // la barre se ferme : elle l'a appris pendant le démarrage
        }
        tray_ = std::move(host);
        startFailing_ = false;
        windowRefreshesLeft_ = kWindowRefreshes;
        saveDelay_.Reset();
        RefreshHostIcons();
        WriteJournal(std::wstring(L"Hébergement démarré (") + std::wstring(reason) + L", " +
                     std::to_wstring(tray_->count()) + L" icône(s) reprise(s) sur " +
                     std::to_wstring(savedCount) + L" enregistrée(s))");
        // La barre ne doit pas prendre notre diffusion pour un redémarrage de
        // l'Explorateur.
        if (host_.announceBroadcast) {
            host_.announceBroadcast();
        }
        TrayHost::AskForIcons();
        return true;
    } catch (...) {
        return false;
    }
}

void NotificationArea::StopHost(std::wstring_view reason) noexcept {
    overflow_.Hide();
    if (tray_) {
        try {
            WriteJournal(std::wstring(L"Hébergement arrêté (") + std::wstring(reason) +
                         L", " + std::to_wstring(trayIcons_.size()) +
                         L" icône(s) affichée(s))");
        } catch (...) {
        }
    }
    SaveHostIcons();
    // Arrêt explicite : un message en cours de traitement peut garder l'objet en
    // vie un peu plus longtemps.
    if (const std::shared_ptr<TrayHost> host = std::exchange(tray_, nullptr)) {
        host->Stop();
    }
    trayIcons_.clear();
    barTrayIcons_ = 0;
}

void NotificationArea::SaveHostIcons() noexcept {
    if (!tray_) {
        return;
    }
    try {
        SaveTrayIcons(tray_->Snapshot());
    } catch (...) {
    }
}

void NotificationArea::RefreshHostIcons() noexcept {
    try {
        // Le panneau ouvert suit les icônes cachées qui arrivent, partent ou
        // changent d'image.
        const auto signature = [this] {
            std::vector<std::pair<std::uint64_t, const IconImage*>> keys;
            for (const TrayHost::Icon& icon : HiddenIcons()) {
                keys.emplace_back(icon.key, icon.image.get());
            }
            return keys;
        };
        const auto before = signature();
        RefreshHostIconsNow();
        if (overflow_.visible() && signature() != before) {
            ShowOverflow();
        }
    } catch (...) {
    }
}

void NotificationArea::RefreshHostIconsNow() noexcept {
    try {
        trayIcons_ = tray_ ? tray_->VisibleIcons() : std::vector<TrayHost::Icon>{};
        // Comme Windows : dans la barre, les icônes qu'il y affiche (réglage
        // relu au plus toutes les quelques secondes) ; les autres derrière la
        // flèche. Chaque groupe garde l'ordre d'arrivée.
        const ULONGLONG now = GetTickCount64();
        if (settingsReadAt_ == 0 || now - settingsReadAt_ >= kNotifySettingsMaxAgeMs) {
            notifySettings_ = ReadNotifySettings();
            settingsReadAt_ = now;
        }
        const auto promoted = [this](const TrayHost::Icon& icon) {
            return IsPromotedIcon(notifySettings_, icon.path, icon.id,
                                  icon.hasGuid ? &icon.guid : nullptr);
        };
        const auto split =
            std::stable_partition(trayIcons_.begin(), trayIcons_.end(), promoted);
        barTrayIcons_ = static_cast<int>(split - trayIcons_.begin());
    } catch (...) {
        barTrayIcons_ = 0;
    }
}

void NotificationArea::EnforceHost() noexcept {
    const bool native = native_taskbar::FindNative() != nullptr;
    const auto now = static_cast<std::int64_t>(GetTickCount64());
    const std::optional<std::int64_t> missingBefore = watch_.missingSince();
    const HostWatch::Action action =
        watch_.Observe(wantHost_, tray_ != nullptr, native, now);
    try {
        if (!missingBefore && watch_.missingSince()) {
            WriteJournal(L"Barre de Windows introuvable : hébergement maintenu en attendant");
        } else if (missingBefore && !watch_.missingSince() &&
                   action == HostWatch::Action::None) {
            WriteJournal(L"Barre de Windows retrouvée après " +
                         std::to_wstring(now - *missingBefore) + L" ms");
        }
    } catch (...) {
    }
    switch (action) {
        case HostWatch::Action::Stop:
            StopHost(L"barre de Windows introuvable depuis 2 s");
            if (host_.redraw) {
                host_.redraw();
            }
            return;
        case HostWatch::Action::Start:
            if (StartHost(L"relance automatique, barre de Windows présente") &&
                host_.redraw) {
                host_.redraw();
            }
            return;
        case HostWatch::Action::None:
            break;
    }
    if (tray_ && native) {
        tray_->Place(BarRect());
    }
}

void NotificationArea::RefreshWindowsAfterHostStart() noexcept {
    if (tray_ && windowRefreshesLeft_ > 0) {
        --windowRefreshesLeft_;
        RefreshMaximizedWindows();
    }
}

void NotificationArea::RestartHost() noexcept {
    StopHost(L"Explorateur redémarré");
    if (wantHost_) {
        StartHost(L"Explorateur redémarré");
    }
}

void NotificationArea::AskForIconsAgain() noexcept {
    if (!tray_) {
        return;
    }
    try {
        WriteJournal(L"Icônes redemandées aux applications (" +
                     std::to_wstring(trayIcons_.size()) + L" affichée(s) avant)");
    } catch (...) {
    }
    if (host_.announceBroadcast) {
        host_.announceBroadcast();
    }
    TrayHost::AskForIcons();
}

void NotificationArea::OnBarMoved() noexcept {
    overflow_.Hide();
    volume_.Hide();
    calendar_.Hide();
    EnforceHost();
}

Rect NotificationArea::BarRect() const noexcept {
    RECT r{};
    GetWindowRect(host_.window, &r);
    return {r.left, r.top, r.right, r.bottom};
}

bool NotificationArea::Update() noexcept {
    bool changed = false;
    try {
        ClockText clock = ReadClock();
        if (clock.time != clock_.time || clock.date != clock_.date) {
            clock_ = std::move(clock);
            changed = true;
        }
    } catch (...) {
    }
    const SystemStatus status = reader_.Read();
    if (status != status_) {
        status_ = status;
        AnimateConnecting();
        changed = true;
    }
    changed = RefreshLanguage() || changed;
    if (tray_ && tray_->Prune()) {
        RefreshHostIcons();
        changed = true;
    }
    // Pendant la marche aussi : un plantage ne prévient pas.
    if (tray_ && saveDelay_.Observe(tray_->revision(),
                                    static_cast<std::int64_t>(GetTickCount64()))) {
        SaveHostIcons();
    }
    // Réglage de Windows modifié (Paramètres > Barre des tâches) : nouveau tri.
    if (tray_ && GetTickCount64() - settingsReadAt_ >= kNotifySettingsMaxAgeMs) {
        std::vector<std::uint64_t> before;
        for (const TrayHost::Icon& icon : trayIcons_) {
            before.push_back(icon.key);
        }
        const int barBefore = barTrayIcons_;
        RefreshHostIcons();
        std::vector<std::uint64_t> after;
        for (const TrayHost::Icon& icon : trayIcons_) {
            after.push_back(icon.key);
        }
        changed = changed || before != after || barBefore != barTrayIcons_;
    }
    return changed;
}

std::vector<SystemIconKind> NotificationArea::SystemIcons() const {
    std::vector<SystemIconKind> icons;
    if (showSystemIcons_) {
        if (status_.hasBattery) {
            icons.push_back(SystemIconKind::Battery);
        }
        icons.push_back(SystemIconKind::Network);
        icons.push_back(SystemIconKind::Volume);
    }
    return icons;
}

int NotificationArea::Layout(int width, int height, int dpi) noexcept {
    try {
        const RightZoneMetrics dip;
        const RightZoneMetrics metrics{ScaleDip(dip.arrow, dpi),       ScaleDip(dip.icon, dpi),
                                       ScaleDip(dip.gap, dpi),         ScaleDip(dip.showDesktop, dpi),
                                       ScaleDip(dip.clockGap, dpi),    ScaleDip(dip.desktopGap, dpi),
                                       ScaleDip(dip.languageGap, dpi)};
        RightZoneContent content;
        content.systemIcons = static_cast<int>(SystemIcons().size());
        content.trayIcons = std::min(barTrayIcons_, static_cast<int>(trayIcons_.size()));
        content.clockWidth =
            static_cast<int>(std::ceil(
                MeasureClock(text_, clock_.time, clock_.date, dpi))) +
            ScaleDip(kClockPaddingDip, dpi);
        // Le bouton de langue accompagne les indicateurs système.
        content.languageWidth = showSystemIcons_ ? LanguageButtonWidth(text_, language_, dpi) : 0;
        RightZoneLayout next = LayoutRightZone(width, height, metrics, content);
        if (next.items.size() != layout_.items.size()) {
            hover_ = pressed_ = -1;
        }
        layout_ = std::move(next);
        UpdateTooltips();
    } catch (...) {
        layout_.left = width;
        layout_.items.clear();
    }
    return layout_.left;
}

NotificationVisual NotificationArea::Visual() const {
    NotificationVisual visual;
    visual.time = clock_.time;
    visual.date = clock_.date;
    visual.language = language_;
    visual.status = status_;
    if (connectingSince_ != 0) {
        visual.connectingBars =
            ConnectingBars(static_cast<std::int64_t>(GetTickCount64() - connectingSince_));
    }
    const std::vector<SystemIconKind> system = SystemIcons();
    for (std::size_t i = 0; i < layout_.items.size(); ++i) {
        ZoneItemVisual item;
        item.item = layout_.items[i];
        item.hover = static_cast<int>(i) == hover_;
        item.pressed = item.hover && static_cast<int>(i) == pressed_;
        // Comme sous Windows 7 : le bouton de la flèche reste allumé tant que son
        // panneau est ouvert.
        if (item.item.kind == ZoneKind::Arrow && overflow_.visible()) {
            item.hover = true;
        }
        if (item.item.kind == ZoneKind::Language && languageMenu_) {
            item.hover = true;
            item.pressed = false;
        }
        const auto index = static_cast<std::size_t>(item.item.index);
        if (item.item.kind == ZoneKind::SystemIcon && index < system.size()) {
            item.system = system[index];
        }
        if (item.item.kind == ZoneKind::TrayIcon && index < trayIcons_.size()) {
            item.icon = trayIcons_[index].image;
        }
        visual.items.push_back(std::move(item));
    }
    return visual;
}

const ZoneItem* NotificationArea::ItemAt(int x, int y) const noexcept {
    for (const ZoneItem& item : layout_.items) {
        const Rect& r = item.bounds;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            return &item;
        }
    }
    return nullptr;
}

POINT NotificationArea::ScreenAnchor(const ZoneItem& item) const noexcept {
    POINT point{(item.bounds.left + item.bounds.right) / 2, 0};
    ClientToScreen(host_.window, &point);
    return point;
}

void NotificationArea::OnMouseMove(int x, int y) noexcept {
    const ZoneItem* item = ItemAt(x, y);
    const int index = item ? static_cast<int>(item - layout_.items.data()) : -1;
    PointPeek(item && item->kind == ZoneKind::ShowDesktop);
    if (item && item->kind == ZoneKind::TrayIcon && tray_ &&
        static_cast<std::size_t>(item->index) < trayIcons_.size()) {
        POINT cursor{x, y};
        ClientToScreen(host_.window, &cursor);
        tray_->SendMouse(trayIcons_[static_cast<std::size_t>(item->index)].key,
                         WM_MOUSEMOVE, cursor);
    }
    if (index != hover_) {
        hover_ = index;
        if (host_.redraw) {
            host_.redraw();
        }
    }
}

void NotificationArea::OnMouseLeave() noexcept {
    PointPeek(false);
    if (hover_ != -1) {
        hover_ = -1;
        if (host_.redraw) {
            host_.redraw();
        }
    }
}

void NotificationArea::OnMouseButton(UINT button, int x, int y) noexcept {
    const ZoneItem* found = ItemAt(x, y);
    const int index = found ? static_cast<int>(found - layout_.items.data()) : -1;
    if (found && found->kind == ZoneKind::TrayIcon) {
        // Les icônes d'applications reçoivent chaque évènement.
        if (tray_ && static_cast<std::size_t>(found->index) < trayIcons_.size()) {
            POINT cursor{x, y};
            ClientToScreen(host_.window, &cursor);
            tray_->SendMouse(trayIcons_[static_cast<std::size_t>(found->index)].key, button,
                             cursor);
        }
    }
    if (button == WM_LBUTTONDOWN || button == WM_RBUTTONDOWN) {
        pressed_ = index;
    } else if (button == WM_LBUTTONUP || button == WM_RBUTTONUP) {
        const bool clicked = index >= 0 && index == pressed_;
        pressed_ = -1;
        if (clicked) {
            const ZoneItem item = *found;
            Click(item, button);
        }
    }
    if (host_.redraw) {
        host_.redraw();
    }
}

void NotificationArea::OpenNativeMenu(NativeSurface menu) noexcept {
    CloseOwnMenus();
    if (closedMenu_ != menu) {  // sinon ce second clic l'a déjà refermé
        SendWindowsShortcut(menu == NativeSurface::Notifications ? 'N' : 'A');
    }
}

void NotificationArea::Click(const ZoneItem& item, UINT button) noexcept {
    const bool left = button == WM_LBUTTONUP;
    switch (item.kind) {
        // Clic : la fenêtre de Windows 7 ; clic droit, ou si elle ne peut pas s'ouvrir :
        // le panneau de Windows (notifications, réglages rapides).
        case ZoneKind::Clock:
            if (!left || !TogglePanel(calendar_, item)) {
                OpenNativeMenu(NativeSurface::Notifications);
            }
            break;
        case ZoneKind::SystemIcon: {
            const std::vector<SystemIconKind> system = SystemIcons();
            const auto index = static_cast<std::size_t>(item.index);
            const bool sound = index < system.size() && system[index] == SystemIconKind::Volume;
            if (!left || !sound || !TogglePanel(volume_, item)) {
                OpenNativeMenu(NativeSurface::QuickSettings);
            }
            break;
        }
        case ZoneKind::ShowDesktop:
            if (left) {
                peekIntent_.Dismiss(1);
                UpdatePeek();
                ToggleDesktop();
            }
            break;
        case ZoneKind::Arrow:
            // Clic : le panneau des icônes cachées (avec l'icône qui fait
            // remonter la barre de Windows) ; clic droit : la barre directement.
            if (left) {
                ToggleOverflow();
            } else {
                RevealNative();
            }
            break;
        case ZoneKind::Language:
            if (left) {
                ShowLanguageMenu(item);
            }
            break;
        case ZoneKind::TrayIcon:
            break;
    }
}

bool NotificationArea::TogglePanel(PanelWindow& panel, const ZoneItem& item) noexcept {
    POINT topLeft{item.bounds.left, item.bounds.top};
    POINT bottomRight{item.bounds.right, item.bounds.bottom};
    ClientToScreen(host_.window, &topLeft);
    ClientToScreen(host_.window, &bottomRight);
    return panel.Toggle({topLeft.x, topLeft.y, bottomRight.x, bottomRight.y}, BarRect().top,
                        colorization_);
}

void NotificationArea::ToggleOverflow() noexcept {
    if (overflow_.visible()) {
        overflow_.Hide();
        return;
    }
    ShowOverflow();
}

std::vector<TrayHost::Icon> NotificationArea::HiddenIcons() const {
    return {trayIcons_.begin() + std::min<std::ptrdiff_t>(
                                     barTrayIcons_,
                                     static_cast<std::ptrdiff_t>(trayIcons_.size())),
            trayIcons_.end()};
}

void NotificationArea::ShowOverflow() noexcept {
    try {
        const std::vector<TrayHost::Icon> rest = HiddenIcons();
        // La flèche est copiée avant d'ouvrir le panneau : en s'ouvrant, il fait
        // redessiner la barre, qui recalcule la zone et remplace layout_.items.
        // Ouvrir le panneau pendant le parcours de cette liste lisait ensuite
        // une liste libérée, et rouvrait le panneau à une position aléatoire
        // (une ouverture sur deux, loin à gauche).
        std::optional<Rect> arrow;
        for (const ZoneItem& item : layout_.items) {
            if (item.kind == ZoneKind::Arrow) {
                arrow = item.bounds;
                break;
            }
        }
        if (!arrow) {
            return;
        }
        POINT topLeft{arrow->left, arrow->top};
        POINT bottomRight{arrow->right, arrow->bottom};
        ClientToScreen(host_.window, &topLeft);
        ClientToScreen(host_.window, &bottomRight);
        overflow_.Show(rest, {topLeft.x, topLeft.y, bottomRight.x, bottomRight.y},
                       BarRect().top, colorization_);
    } catch (...) {
    }
}

void NotificationArea::CloseOwnMenus() noexcept {
    overflow_.Hide();
    volume_.Hide();
    calendar_.Hide();
    if (host_.closeMenus) {
        host_.closeMenus();
    }
}

// La barre native, laissée en masquage automatique, remonte avec Win+B. Elle reste
// tant que le premier plan est à elle ou à l'un de ses menus (NativeReveal) ; pendant
// qu'un menu est ouvert, NativeKeeper empêche Windows de la rentrer.
void NotificationArea::RevealNative() noexcept {
    if (!host_.holdNative) {
        return;
    }
    CloseOwnMenus();
    if (!reveal_.active()) {
        TrackLastApp();
        host_.holdNative(true);
    }
    nativeMenu_.reset();
    reveal_.Start(static_cast<std::int64_t>(GetTickCount64()));
    SendWindowsShortcut('B');
    SetTimer(host_.window, kRevealTimerId, kRevealMovingMs, nullptr);
}

void NotificationArea::EndReveal() noexcept {
    if (!reveal_.active()) {
        return;
    }
    reveal_.Stop();
    KillTimer(host_.window, kRevealTimerId);
    keeper_.Drop();
    hideButton_.Hide();
    if (host_.holdNative) {
        host_.holdNative(false);
    }
}

void NotificationArea::FollowReveal() noexcept {
    const HWND native = native_taskbar::FindNative();
    RECT place{};
    MONITORINFO monitor{sizeof(monitor)};
    if (!native || !GetWindowRect(native, &place) ||
        !GetMonitorInfoW(MonitorFromWindow(native, MONITOR_DEFAULTTONEAREST), &monitor)) {
        EndReveal();  // l'Explorateur redémarre
        return;
    }
    const Rect bar{place.left, place.top, place.right, place.bottom};
    const auto now = static_cast<std::int64_t>(GetTickCount64());
    const bool retracted =
        !IsWindowVisible(native) ||
        NativeRetracted(bar, monitor.rcMonitor.bottom, static_cast<int>(GetDpiForWindow(native)));
    const HWND foreground = GetForegroundWindow();
    const NativeSurface surface = NativeSurfaceOf(foreground);
    // Notre bouton enfoncé : rien ne change jusqu'au relâchement.
    const RevealFocus focus = foreground == hideButton_.window()
                                  ? RevealFocus::Unknown
                                  : RevealFocusOf(foreground, surface);
    if (reveal_.Observe(focus, retracted, now)) {
        EndReveal();
        return;
    }
    if (focus != RevealFocus::Unknown) {
        keeper_.Hold(NeedsHold(surface));
        nativeMenu_.reset();
        if (RECT menu{}; IsNativeMenu(surface) && GetWindowRect(foreground, &menu)) {
            nativeMenu_ = Rect{menu.left, menu.top, menu.right, menu.bottom};
        }
    }
    bool moving = reveal_.Starting(now);
    if (retracted) {
        hideButton_.Hide();
    } else {
        moving = hideButton_.Follow(native, bar, nativeMenu_ ? &*nativeMenu_ : nullptr) || moving;
    }
    SetTimer(host_.window, kRevealTimerId, moving ? kRevealMovingMs : kRevealRestMs, nullptr);
}

bool NotificationArea::NativeRising() const noexcept {
    return reveal_.Starting(static_cast<std::int64_t>(GetTickCount64()));
}

void NotificationArea::HideNative() noexcept {
    // Le clic sur le bouton lui a donné le premier plan, ce qui a fermé les menus de
    // Windows : il revient à la fenêtre qui l'avait.
    GiveForegroundBack();
    EndReveal();
}

void NotificationArea::AnimateConnecting() noexcept {
    const bool connecting = status_.network == NetworkKind::Connecting;
    if (connecting == (connectingSince_ != 0)) {
        return;
    }
    if (connecting) {
        connectingSince_ = GetTickCount64();
        SetTimer(host_.window, kConnectingTimerId, kConnectingStepMs, nullptr);
    } else {
        connectingSince_ = 0;
        KillTimer(host_.window, kConnectingTimerId);
    }
}

void NotificationArea::PointPeek(bool overShowDesktop) noexcept {
    const auto now = static_cast<std::int64_t>(GetTickCount64());
    peekIntent_.Point(overShowDesktop && aeroPeek_ ? 1 : 0, false, now);
    if (const auto deadline = peekIntent_.deadline()) {
        SetTimer(host_.window, kPeekTimerId,
                 static_cast<UINT>(std::max<std::int64_t>(USER_TIMER_MINIMUM,
                                                          *deadline - now)),
                 nullptr);
    }
}

void NotificationArea::UpdatePeek() noexcept {
    const bool wanted = peekIntent_.shown() != 0 && aeroPeek_;
    if (wanted == peeking_) {
        return;
    }
    peeking_ = wanted;
    if (!wanted) {
        peek_.Hide();
        return;
    }
    try {
        peek_.Show(nullptr, host_.windows ? host_.windows() : std::vector<HWND>{},
                   host_.window);
    } catch (...) {
        peeking_ = false;
    }
}

bool NotificationArea::OnTimer(UINT_PTR id) noexcept {
    if (id == kPeekTimerId) {
        const auto now = static_cast<std::int64_t>(GetTickCount64());
        if (peekIntent_.Tick(now)) {
            UpdatePeek();
        }
        if (!peekIntent_.deadline()) {
            KillTimer(host_.window, kPeekTimerId);
        }
        return true;
    }
    if (id == kConnectingTimerId) {
        if (connectingSince_ != 0 && showSystemIcons_ && host_.redraw) {
            host_.redraw();
        }
        return true;
    }
    if (id == kRevealTimerId) {
        FollowReveal();
        return true;
    }
    return false;
}

// --- Infobulles ---

std::wstring NotificationArea::TooltipText(std::size_t index) const {
    if (index >= layout_.items.size()) {
        return {};
    }
    const ZoneItem& item = layout_.items[index];
    const auto position = static_cast<std::size_t>(item.index);
    switch (item.kind) {
        case ZoneKind::Clock:
            return clock_.tooltip;
        case ZoneKind::ShowDesktop:
            return L"Afficher le bureau";
        case ZoneKind::Arrow:
            return L"Afficher les icônes cachées";
        case ZoneKind::Language:
            return languageName_;
        case ZoneKind::TrayIcon:
            return position < trayIcons_.size() ? trayIcons_[position].tip : L"";
        case ZoneKind::SystemIcon: {
            const std::vector<SystemIconKind> system = SystemIcons();
            if (position >= system.size()) {
                return {};
            }
            if (system[position] == SystemIconKind::Volume) {
                if (!status_.hasAudio) {
                    return L"Aucun périphérique audio";
                }
                return status_.muted
                           ? L"Son coupé"
                           : L"Volume : " + std::to_wstring(status_.volume) + L" %";
            }
            if (system[position] == SystemIconKind::Battery) {
                return L"Batterie : " + std::to_wstring(status_.battery) + L" %" +
                       (status_.charging ? L" (sur secteur)" : L"");
            }
            if (status_.network == NetworkKind::None) {
                return L"Aucun réseau";
            }
            if (status_.network == NetworkKind::Connecting) {
                return L"Connexion au réseau sans fil en cours";
            }
            // Comme Windows 7 : le nom de la connexion, puis l'accès à Internet.
            const std::wstring name =
                !status_.networkName.empty() ? status_.networkName
                : status_.network == NetworkKind::Wired ? L"Réseau filaire"
                                                        : L"Réseau sans fil";
            const bool unknown =
                status_.network == NetworkKind::Wireless && status_.signalBars < 0;
            return name + (status_.internet ? L"\nAccès Internet" : L"\nPas d'accès Internet") +
                   (unknown ? L"\nForce du signal inconnue" : L"");
        }
    }
    return {};
}

void NotificationArea::UpdateTooltips() noexcept {
    if (!tooltip_) {
        return;
    }
    try {
        std::vector<Rect> rects;
        for (const ZoneItem& item : layout_.items) {
            rects.push_back(item.bounds);
        }
        if (rects == tooltipRects_) {
            return;
        }
        TOOLINFOW tool{};
        tool.cbSize = TTTOOLINFOW_V2_SIZE;
        tool.hwnd = host_.window;
        for (std::size_t i = 0; i < tooltipRects_.size(); ++i) {
            tool.uId = i + 1;
            SendMessageW(tooltip_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
        }
        for (std::size_t i = 0; i < rects.size(); ++i) {
            tool.uFlags = TTF_SUBCLASS;
            tool.uId = i + 1;
            tool.rect = {rects[i].left, rects[i].top, rects[i].right, rects[i].bottom};
            tool.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
        }
        tooltipRects_ = std::move(rects);
    } catch (...) {
    }
}

bool NotificationArea::OnNotify(NMHDR* header, LRESULT& result) noexcept {
    if (!header || header->hwndFrom != tooltip_ || header->idFrom == 0) {
        return false;
    }
    if (header->code == TTN_SHOW) {
        // Comme sous Windows 7 : l'infobulle est centrée au-dessus de l'icône,
        // entièrement au-dessus de la barre, et remise au premier plan (elle
        // perd ce statut quand la barre est descendue puis remontée, par exemple
        // autour d'un jeu en plein écran, et passait alors derrière les fenêtres).
        const std::size_t index = header->idFrom - 1;
        if (index >= layout_.items.size()) {
            return false;
        }
        RECT tip{};
        GetWindowRect(tooltip_, &tip);
        const int width = tip.right - tip.left;
        const int height = tip.bottom - tip.top;
        const ZoneItem& item = layout_.items[index];
        POINT center{(item.bounds.left + item.bounds.right) / 2, 0};
        ClientToScreen(host_.window, &center);
        const Rect bar = BarRect();
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(host_.window, MONITOR_DEFAULTTONEAREST), &monitor);
        const int dpi = static_cast<int>(GetDpiForWindow(host_.window));
        const int x = std::clamp(static_cast<int>(center.x) - width / 2, static_cast<int>(monitor.rcMonitor.left),
                                 std::max(static_cast<int>(monitor.rcMonitor.left),
                                          static_cast<int>(monitor.rcMonitor.right) - width));
        const int y = std::max(static_cast<int>(monitor.rcMonitor.top),
                               bar.top - ScaleDip(kTooltipGapDip, dpi > 0 ? dpi : 96) - height);
        SetWindowPos(tooltip_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        result = TRUE;  // position choisie ici
        return true;
    }
    if (header->code != TTN_GETDISPINFOW) {
        return false;
    }
    try {
        tooltipText_ = TooltipText(header->idFrom - 1);
        reinterpret_cast<NMTTDISPINFOW*>(header)->lpszText = tooltipText_.data();
    } catch (...) {
    }
    return true;
}

// Nombre d'éléments, puis pour l'indice donné : son type (mot haut) et son
// centre en abscisse (mot bas) ; enfin le nombre d'icônes hébergées.
LRESULT NotificationArea::Query(UINT message, std::size_t index) const noexcept {
    if (message == kQueryZoneCountMessage) {
        return static_cast<LRESULT>(layout_.items.size());
    }
    if (message == kQueryHostedCountMessage) {
        return tray_ ? static_cast<LRESULT>(trayIcons_.size()) : -1;
    }
    if (index >= layout_.items.size()) {
        return -1;
    }
    const ZoneItem& item = layout_.items[index];
    return MAKELRESULT((item.bounds.left + item.bounds.right) / 2,
                       static_cast<int>(item.kind));
}

}  // namespace seventaskbar
