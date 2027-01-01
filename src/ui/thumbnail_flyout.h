#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/hover_intent.h"
#include "core/thumbnail_layout.h"
#include "render/backdrop.h"
#include "render/flyout_paint.h"
#include "render/surface.h"
#include "ui/dwm_thumbnail.h"
#include "ui/peek_window.h"
#include "shell/native_surface.h"
#include "shell/wallpaper.h"

namespace seventaskbar {

// Ce qu'il faut savoir d'un bouton pour montrer ses miniatures.
struct FlyoutSource {
    std::vector<HWND> windows;
    int anchorX = 0;  // centre du bouton, en coordonnées d'écran
    int barTop = 0;
    HWND active = nullptr;
    std::vector<HWND> allWindows;  // pour les contours de l'aperçu
};

struct FlyoutStyle {
    std::uint32_t colorization = 0xFF3A6EA5u;
    bool enabled = true;  // miniatures au survol
    bool peek = true;     // aperçu au survol d'une miniature
    // Fond identique à celui de la barre.
    float strength = 1.0f;  // barOpacity, 0 à 1
    // Flou calculé ("backdrop": "blur") : ce qu'il y a derrière le panneau,
    // capturé à l'ouverture ; à défaut, le fond d'écran ; en dernier recours,
    // le flou de Windows.
    bool computedBlur = false;
    std::shared_ptr<const WallpaperStrip> wallpaper;
    float blurSigma = 0.0f;  // pixels
};

// La fenêtre de verre des miniatures et son aperçu. La barre lui indique le
// bouton survolé ; elle gère ses délais, sa souris et ses actions.
class ThumbnailFlyout {
public:
    // Renvoie nullopt si le bouton n'a pas ou plus de fenêtres.
    using SourceProvider = std::function<std::optional<FlyoutSource>(std::uint64_t)>;

    ThumbnailFlyout() = default;
    ~ThumbnailFlyout();
    ThumbnailFlyout(const ThumbnailFlyout&) = delete;
    ThumbnailFlyout& operator=(const ThumbnailFlyout&) = delete;

    bool Create(HINSTANCE instance, SourceProvider provider) noexcept;
    void SetStyle(const FlyoutStyle& style) noexcept;

    // Bouton survolé dans la barre, 0 si aucun.
    void Hover(std::uint64_t button) noexcept;
    // Ouvre tout de suite (clic). Renvoie false si les miniatures ne peuvent pas
    // être affichées : trop de fenêtres, par exemple.
    bool ShowNow(std::uint64_t button) noexcept;
    // Ferme, et ne rouvre pas pour `button` tant qu'il n'a pas été quitté.
    void Dismiss(std::uint64_t button = 0) noexcept;
    // Les fenêtres ou leurs titres ont pu changer.
    void Sync() noexcept;

private:
    struct Item {
        HWND window = nullptr;
        std::wstring title;
        DwmThumbnail thumbnail;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    LRESULT HandleQuery(UINT message, std::size_t index) noexcept;

    void OnIntentChanged() noexcept;
    bool Open(std::uint64_t button) noexcept;
    // Capture ce qu'il y a derrière le panneau (`screen` : l'écran ; `slide` :
    // course du glissement d'ouverture, en pixels).
    void CaptureBehind(const Rect& screen, int slide) noexcept;
    void Close() noexcept;
    void ArmTimers() noexcept;
    void OnDeadline() noexcept;
    void Animate() noexcept;
    void Redraw() noexcept;
    void UpdateThumbnails() noexcept;

    void OnMouseMove(int x, int y) noexcept;
    void OnMouseLeave() noexcept;
    void OnClick(int x, int y, bool middle) noexcept;
    void UpdatePeek() noexcept;
    // Indice de la case sous le point, ou -1.
    int ItemAt(int x, int y) const noexcept;

    HWND window_ = nullptr;
    SourceProvider provider_;
    FlyoutStyle style_;
    bool styled_ = false;  // SetStyle déjà appelé (flou du système appliqué)
    bool systemBlur_ = false;
    // Le panneau peut être retiré des captures : on peut capturer ce qu'il y a
    // derrière lui même quand il est déjà affiché.
    bool excludedFromCapture_ = false;
    std::shared_ptr<const WallpaperStrip> behind_;  // capture à l'ouverture
    CompositionSurface surface_;
    BackdropCache backdrop_;
    GlowText text_;
    PeekWindow peek_;
    // Ouverture après 400 ms de survol ; la fermeture laisse le temps de
    // rejoindre le panneau.
    HoverIntent intent_{400, 120, 350};
    HoverIntent peekIntent_{500, 60, 120};
    std::uint64_t button_ = 0;  // bouton dont le panneau est affiché
    std::uint64_t pointed_ = 0;
    HWND peeked_ = nullptr;
    std::vector<Item> items_;
    ThumbnailLayout layout_;
    FlyoutSource source_;
    int hoverItem_ = -1;
    bool hoverClose_ = false;
    bool mouseInside_ = false;
    bool busy_ = false;
    NativeMenuWatch nativeMenu_;
    ULONGLONG openedAt_ = 0;
    float opening_ = 1.0f;
};

}  // namespace seventaskbar
