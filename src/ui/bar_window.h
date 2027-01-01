#pragma once

#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <thread>
#include <vector>

#include "core/animation.h"
#include "core/geometry.h"
#include "core/native_reveal.h"

#include "appbar/appbar.h"
#include "render/renderer.h"
#include "shell/config_store.h"
#include "shell/wallpaper.h"
#include "shell/journal.h"
#include "shell/window_capture.h"
#include "ui/button_list.h"
#include "ui/button_tip.h"
#include "ui/frame_pacer.h"
#include "ui/settings_window.h"
#include "ui/notification_area.h"
#include "ui/thumbnail_flyout.h"
#include "ui/resize_guard.h"

namespace seventaskbar {

// La fenêtre de la barre. Elle suppose la barre native déjà masquée.
class BarWindow {
public:
    BarWindow() = default;
    ~BarWindow();
    BarWindow(const BarWindow&) = delete;
    BarWindow& operator=(const BarWindow&) = delete;

    // Crée la fenêtre et réserve aussitôt sa place en bas de l'écran (zone de
    // travail), avant le reste de l'initialisation : à l'ouverture de session,
    // les icônes du bureau suivent la zone de travail.
    bool Create(HINSTANCE instance) noexcept;
    // Masque la barre native, finit de placer l'AppBar et affiche la fenêtre.
    bool Activate() noexcept;
    // Retire l'AppBar puis restaure la barre native. Peut être appelé deux fois.
    void Deactivate() noexcept;

private:
    // Bouton enfoncé, puis éventuellement tiré.
    struct Drag {
        std::uint64_t id = 0;
        int startX = 0;
        int grab = 0;  // du bord gauche du bouton au curseur
        int left = 0;  // position du bouton tiré
        bool moving = false;
        bool reordered = false;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    // Un clic sur la barre ferme le menu de Windows ouvert : préparé au survol, terminé
    // quand le bouton s'enfonce.
    void OnHover() noexcept;
    void OnButtonDown() noexcept;
    // La barre peut-elle prendre le premier plan ? Seulement survolée, menu ouvert.
    void SetActivatable(bool activatable) noexcept;
    LRESULT HandleQuery(UINT message, std::size_t index) noexcept;
    void Reposition() noexcept;
    void ShowNative(bool show) noexcept;
    void ApplyNative() noexcept;
    void OnNativeApplied(bool shown, bool done) noexcept;
    void FinishNativeWork() noexcept;
    // Enregistre l'AppBar si besoin et réserve la bande du bas de l'écran
    // principal, sans afficher la fenêtre ni rien redessiner.
    bool ReserveWorkArea() noexcept;
    void Redraw() noexcept;
    void RefreshColorization() noexcept;
    void ApplyConfig(const Config& previous) noexcept;
    void ReloadConfig() noexcept;
    void SavePins(const std::vector<Pin>& pins) noexcept;
    void OnExplorerRestarted() noexcept;
    void StartEnforcing() noexcept;
    // « Afficher le bureau » (bouton, Win+D) fait passer le bureau au-dessus de
    // tout, y compris des fenêtres « toujours au premier plan » : la barre est
    // remise au-dessus si une fenêtre ordinaire la recouvre.
    void KeepOnTop() noexcept;
    // Plein écran : voir FullscreenLayer (core/geometry.h).
    void UpdateFullscreenLayer() noexcept;
    // La fenêtre, visible et non réduite, recouvre tout l'écran de la barre.
    bool IsFullscreen(HWND window) const noexcept;
    // Menu Démarrer (Open-Shell ou Windows) ou recherche de Windows.
    static bool IsStartMenu(HWND window) noexcept;

    int Dpi() const noexcept;
    int IconSize() const noexcept;
    int StartZoneWidth() const noexcept;
    // Un rectangle par bouton, y compris ceux qui disparaissent.
    std::vector<Rect> ButtonRects() const;
    // Identifiant du bouton sous le point, ou 0.
    std::uint64_t ButtonAt(int x, int y) const noexcept;
    bool IsInStartZone(int x, int y) const noexcept;

    void RefreshButtons() noexcept;
    void OnShellHook(WPARAM code, HWND target) noexcept;
    void SetOrbState(bool hover, bool pressed) noexcept;
    void SetButtonState(std::uint64_t hover, std::uint64_t pressed) noexcept;
    // Nom d'une appli épinglée non lancée, au survol.
    void UpdateButtonTip() noexcept;
    // Boucle d'images : tourne seulement tant qu'une animation est en cours.
    void StartAnimating() noexcept;
    void OnFrame() noexcept;

    void OnMouseMove(int x, int y) noexcept;
    void OnLeftDown(int x, int y) noexcept;
    void OnLeftUp(int x, int y) noexcept;
    void UpdateDrag(int x) noexcept;
    void EndDrag() noexcept;
    // Abscisse de chaque bouton, puis glissement de ceux qui ont changé de place
    // (sauf `skip`). Lèvent une exception si la mémoire manque.
    std::vector<std::pair<std::uint64_t, int>> ButtonLefts() const;
    void SlideFrom(const std::vector<std::pair<std::uint64_t, int>>& before,
                   std::uint64_t skip);

    void ClickButton(std::uint64_t id, bool newInstance) noexcept;
    void LaunchNewInstance(std::uint64_t id) noexcept;
    void ShowWindowList(std::uint64_t id) noexcept;
    void ShowButtonMenu(std::uint64_t id) noexcept;
    void ShowBarMenu(POINT screenPoint) noexcept;
    void OpenSettings() noexcept;
    // Point d'ancrage d'un menu : au-dessus du bouton.
    POINT MenuAnchor(std::uint64_t id) const noexcept;
    void ImportWindowsPins() noexcept;
    // Fenêtres et position d'un bouton, pour le panneau des miniatures.
    std::optional<FlyoutSource> FlyoutSourceFor(std::uint64_t id) const;
    void UpdateFlyoutStyle() noexcept;
    void CreateNotificationArea(HINSTANCE instance) noexcept;
    void ApplyNotificationConfig() noexcept;
    // Recalcule la zone de droite et renvoie la limite des boutons.
    void LayoutNotificationArea() noexcept;
    bool InNotificationArea(int x, int y) const noexcept;
    std::uint32_t GlassColor() const noexcept;
    void ApplyBackdrop() noexcept;
    // Relit le fond d'écran derrière la barre si le flou calculé est demandé et
    // que l'image, son réglage, la position de la barre ou le flou ont changé.
    // Renvoie true si le fond a changé.
    bool RefreshWallpaper() noexcept;
    // Fenêtres qui passent sous la barre (bords visibles), de la plus haute à la
    // plus basse.
    std::vector<HWND> WindowsBehindBar(const Rect& bar) const;
    // Vraie transparence : tant que des fenêtres passent sous la barre, elles
    // sont capturées une par une (WindowCapturer) et posées sur le fond d'écran ;
    // sinon, le fond d'écran seul. Renvoie true si le fond a changé.
    // `enumerate` : recherche complète des fenêtres (détection, toutes les 100 ms) ;
    // sinon, à chaque image, seules les fenêtres déjà repérées sont reprises.
    bool RefreshBehind(bool enumerate) noexcept;
    // Cadence : détection lente sans fenêtre dessous ; avec, une image par
    // rafraîchissement de l'écran.
    void OnBehindTimer() noexcept;
    void OnBehindFrame() noexcept;
    double RefreshRate() const noexcept;
    int BlurSigma() const noexcept;
    // Bande d'écran utile au fond de la barre : la barre et, au-dessus, de quoi
    // nourrir le flou. Vide si la barre ou l'écran sont introuvables.
    Rect BackdropArea(Rect* monitor = nullptr) const noexcept;
    // Relit l'image du bouton Démarrer d'Open-Shell si son réglage a changé.
    // Renvoie true si l'image affichée a pu changer.
    bool RefreshStartImage() noexcept;
    // Relit la couleur du menu d'Open-Shell ; true si elle a changé.
    bool RefreshOpenShellColor() noexcept;

    HWND window_ = nullptr;
    AppBar appBar_;
    Renderer renderer_;
    std::unique_ptr<ConfigStore> config_;
    std::unique_ptr<ButtonList> list_;
    std::unique_ptr<ThumbnailFlyout> flyout_;
    ButtonTip tip_;
    std::unique_ptr<NotificationArea> notification_;
    // Fond d'écran de la bande utile à la barre (BackdropArea).
    std::shared_ptr<const WallpaperStrip> wallpaper_;
    // Capture de ce qu'il y a sous la barre, quand une fenêtre y passe.
    std::shared_ptr<const WallpaperStrip> behind_;
    WindowCapturer capturer_{&CreateWindowCaptureEngine, &WriteJournal};
    FramePacer behindPacer_;
    SettingsWindow settings_;
    // Fenêtre agrandie vers le bas jusque sous la barre : ramenée au-dessus.
    ResizeGuard resizeGuard_;
    std::vector<HWND> behindWindows_;  // repérées à la dernière recherche
    std::uint64_t behindFrames_ = 0;  // images composées, pour les essais
    std::wstring wallpaperKey_;  // ce qui a servi à la dernière lecture
    IconPtr startImage_;
    // Couleur du menu d'Open-Shell, relue chaque seconde si "color": "openshell".
    std::optional<std::uint32_t> openShellColor_;
    std::wstring startImageKey_;
    Drag drag_;
    UINT taskbarCreatedMessage_ = 0;
    UINT shellHookMessage_ = 0;
    std::uint32_t systemColor_ = 0xFF3A6EA5u;
    std::uint64_t hoverButton_ = 0;
    std::uint64_t pressedButton_ = 0;
    std::chrono::steady_clock::time_point lastFrame_{};
    int cursorX_ = 0;
    int iconPixels_ = 0;  // taille à laquelle les icônes ont été chargées
    int startupTicksLeft_ = 0;
    bool active_ = false;
    bool positioning_ = false;
    bool nativeWanted_ = false;  // la barre de Windows à la place de la nôtre
    std::thread nativeWork_;     // changement en cours chez Windows
    bool hovered_ = false;  // curseur sur la barre
    NativeSurface openMenu_ = NativeSurface::None;    // menu de Windows ouvert, au survol
    NativeSurface closedMenu_ = NativeSurface::None;  // fermé par le clic en cours
    int ownBroadcasts_ = 0;    // TaskbarCreated que nous avons nous-mêmes envoyés
    // Fenêtre de la barre de Windows connue : une autre signale un redémarrage
    // de l'Explorateur.
    HWND knownNative_ = nullptr;
    bool listBusy_ = false;  // une opération sur la liste est en cours
    bool animating_ = false;
    bool slowFrames_ = false;
    bool fullScreenAppOpen_ = false;  // signalé par Windows (ABN_FULLSCREENAPP)
    bool belowFullscreen_ = false;    // la barre est sous l'application plein écran
    FullscreenLayer fullscreenLayer_;
    HWND fullscreenWindow_ = nullptr;  // dernière fenêtre vue en plein écran
    bool orbHover_ = false;
    bool orbPressed_ = false;
    Fade orbHoverFade_;
    Fade orbPressFade_;
};

}  // namespace seventaskbar
