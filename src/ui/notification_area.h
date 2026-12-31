#pragma once

#include <windows.h>

#include <commctrl.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/config.h"
#include "core/host_watch.h"
#include "core/notify_settings.h"
#include "core/hover_intent.h"
#include "core/native_reveal.h"
#include "core/save_delay.h"
#include "core/right_zone.h"
#include "render/notification_paint.h"
#include "shell/system_info.h"
#include "tray/tray_host.h"
#include "ui/calendar_window.h"
#include "ui/native_hide_button.h"
#include "ui/native_keeper.h"
#include "ui/overflow_window.h"
#include "ui/peek_window.h"
#include "ui/volume_window.h"

namespace seventaskbar {

// La zone de droite de la barre : flèche, icônes, indicateurs, horloge et
// « Afficher le bureau ». Elle est dessinée dans la fenêtre de la barre, qui lui
// transmet la souris, ses minuteurs et ses notifications d'infobulle.
class NotificationArea {
public:
    struct Host {
        HWND window = nullptr;  // la barre
        std::function<void()> redraw;
        // Fenêtres à représenter dans l'aperçu du bureau.
        std::function<std::vector<HWND>()> windows;
        // La barre native doit rester visible (true) ou être remasquée (false).
        std::function<void(bool)> holdNative;
        // Ferme les menus de la barre qui ne sont pas à la zone de notification.
        std::function<void()> closeMenus;
        // Appelé juste avant que l'hébergement diffuse TaskbarCreated.
        std::function<void()> announceBroadcast;
    };

    NotificationArea() = default;
    ~NotificationArea();
    NotificationArea(const NotificationArea&) = delete;
    NotificationArea& operator=(const NotificationArea&) = delete;

    bool Create(HINSTANCE instance, Host host);
    // Ferme tout ce qui est ouvert et arrête l'hébergement.
    void Shutdown() noexcept;
    void ApplyConfig(const Config& config, std::uint32_t colorization) noexcept;

    // Relit l'heure et l'état du système. Renvoie true s'il faut redessiner.
    bool Update() noexcept;
    // Recalcule les positions. Renvoie la limite droite des boutons de tâches.
    int Layout(int width, int height, int dpi) noexcept;
    int left() const noexcept { return layout_.left; }
    NotificationVisual Visual() const;
    GlowText& text() noexcept { return text_; }
    // La barre a changé de place ou de taille.
    void OnBarMoved() noexcept;

    bool Contains(int x, int y) const noexcept { return ItemAt(x, y) != nullptr; }
    void OnMouseMove(int x, int y) noexcept;
    void OnMouseLeave() noexcept;
    // `button` : WM_LBUTTONDOWN, WM_LBUTTONUP, etc.
    void OnMouseButton(UINT button, int x, int y) noexcept;
    // Un clic commence sur la barre ; il vient de fermer le menu de Windows `closed`,
    // ou aucun (None).
    void OnClickStart(NativeSurface closed) noexcept { closedMenu_ = closed; }
    // Rend le premier plan à la dernière application active, sinon au bureau.
    void GiveForegroundBack() noexcept;
    bool OnTimer(UINT_PTR id) noexcept;
    // La barre de Windows, appelée à l'instant, est peut-être en train de monter :
    // l'Explorateur ne répond pas pendant cette animation (200 ms).
    bool NativeRising() const noexcept;
    // `result` : valeur à renvoyer pour WM_NOTIFY quand la fonction renvoie true.
    bool OnNotify(NMHDR* header, LRESULT& result) noexcept;
    // Garde l'hôte devant la barre de Windows ; l'arrête si elle reste
    // introuvable, le relance quand elle est de nouveau là (voir HostWatch).
    void EnforceHost() noexcept;
    // À appeler chaque seconde : pendant les premières secondes de l'hébergement,
    // fait recalculer leur cadre aux fenêtres agrandies avant lui.
    void RefreshWindowsAfterHostStart() noexcept;
    // L'Explorateur a redémarré : relance l'hébergement s'il est demandé.
    void RestartHost() noexcept;
    // Hébergement actif : demande de nouveau leurs icônes aux applications.
    void AskForIconsAgain() noexcept;
    // La langue de saisie ou la fenêtre active a changé. Renvoie true si le
    // bouton de langue change de texte.
    bool RefreshLanguage() noexcept;

    // Diagnostic en lecture seule pour les essais.
    LRESULT Query(UINT message, std::size_t index) const noexcept;

private:
    const ZoneItem* ItemAt(int x, int y) const noexcept;
    std::vector<SystemIconKind> SystemIcons() const;
    // `reason` : pour le journal.
    bool StartHost(std::wstring_view reason) noexcept;
    void StopHost(std::wstring_view reason) noexcept;
    // Enregistre les icônes hébergées, pour les reprendre à la prochaine relance.
    void SaveHostIcons() noexcept;
    void RefreshHostIcons() noexcept;
    void RefreshHostIconsNow() noexcept;
    // Icônes derrière la flèche, dans l'ordre.
    std::vector<TrayHost::Icon> HiddenIcons() const;
    void ShowOverflow() noexcept;
    void Click(const ZoneItem& item, UINT button) noexcept;
    // Fait remonter la barre de Windows, avec le bouton « Masquer ».
    void RevealNative() noexcept;
    void EndReveal() noexcept;
    // Suit la barre de Windows remontée, et la remasque quand on la quitte.
    void FollowReveal() noexcept;
    // Bouton « Masquer » : ferme les menus de Windows et remasque sa barre.
    void HideNative() noexcept;
    // Note l'application active dans `lastApp_`.
    void TrackLastApp() noexcept;
    // Réglages rapides ou notifications, sauf si le clic en cours vient de les fermer.
    void OpenNativeMenu(NativeSurface menu) noexcept;
    // Un menu de Windows va s'ouvrir : les nôtres se ferment.
    void CloseOwnMenus() noexcept;
    void ToggleOverflow() noexcept;
    // Ouvre ou ferme le volume ou le calendrier au-dessus de `item`.
    bool TogglePanel(PanelWindow& panel, const ZoneItem& item) noexcept;
    // Menu des langues de saisie, comme sous Windows 7.
    void ShowLanguageMenu(const ZoneItem& item) noexcept;
    void PointPeek(bool overShowDesktop) noexcept;
    void UpdatePeek() noexcept;
    void UpdateTooltips() noexcept;
    // Anime l'indicateur réseau tant qu'une connexion Wi-Fi est en cours.
    void AnimateConnecting() noexcept;
    std::wstring TooltipText(std::size_t index) const;
    Rect BarRect() const noexcept;
    POINT ScreenAnchor(const ZoneItem& item) const noexcept;

    Host host_;
    HINSTANCE instance_ = nullptr;
    HWND tooltip_ = nullptr;
    GlowText text_;
    SystemStatusReader reader_;
    SystemStatus status_;
    ClockText clock_;
    // Bouton de langue : langue de `lastApp_`.
    std::wstring language_;
    std::wstring languageName_;
    // Dernière fenêtre active d'une application : ni la barre, ni un menu de Windows.
    HWND lastApp_ = nullptr;
    bool languageMenu_ = false;
    std::shared_ptr<TrayHost> tray_;
    std::vector<TrayHost::Icon> trayIcons_;
    OverflowWindow overflow_;
    PeekWindow peek_;
    VolumeWindow volume_;
    CalendarWindow calendar_;
    NativeHideButton hideButton_;
    NativeKeeper keeper_;
    HoverIntent peekIntent_{500, 0, 0};
    RightZoneLayout layout_;
    std::vector<Rect> tooltipRects_;
    std::wstring tooltipText_;
    std::uint32_t colorization_ = 0xFF3A6EA5u;
    int hover_ = -1;    // indice dans layout_.items
    int pressed_ = -1;
    int barTrayIcons_ = 0;  // en tête de trayIcons_ : affichées dans la barre
    std::vector<NotifySetting> notifySettings_;
    ULONGLONG settingsReadAt_ = 0;
    bool showSystemIcons_ = true;
    bool wantHost_ = false;
    bool startingHost_ = false;
    bool startFailing_ = false;  // échec déjà noté au journal
    // Icônes enregistrées après 2 s de calme, ou au plus tard au bout de 30 s.
    SaveDelay saveDelay_{2000, 30000};
    int windowRefreshesLeft_ = 0;  // voir RefreshWindowsAfterHostStart
    // Arrêt après 2 s sans barre native ; relance au plus toutes les 5 s.
    HostWatch watch_{2000, 5000};
    bool aeroPeek_ = true;
    bool peeking_ = false;
    // Remasquée si elle n'a pas pris le premier plan après 1,5 s, ou dès qu'une autre
    // application le garde 120 ms.
    NativeReveal reveal_{1500, 120};
    NativeSurface closedMenu_ = NativeSurface::None;  // voir OnClickStart
    std::optional<Rect> nativeMenu_;  // menu de Windows ouvert pendant ce temps
    ULONGLONG connectingSince_ = 0;  // 0 : pas de connexion Wi-Fi en cours
};

}  // namespace seventaskbar
