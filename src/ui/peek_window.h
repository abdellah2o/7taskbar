#pragma once

#include <windows.h>

#include <vector>

#include "render/peek_paint.h"
#include "render/surface.h"
#include "ui/dwm_thumbnail.h"

namespace seventaskbar {

// Imitation d'Aero Peek avec la seule API officielle des miniatures : un voile
// sur la zone de travail montre le bureau, des plaques de verre à la place des
// autres fenêtres, et la fenêtre visée à sa taille réelle.
//
// DWM compose les miniatures au-dessus du contenu de leur fenêtre. Il en faut
// donc deux : le fond porte la miniature du bureau ; celle du dessus porte les
// contours, et par-dessus la miniature de la fenêtre visée.
class PeekWindow {
public:
    PeekWindow() = default;
    ~PeekWindow();
    PeekWindow(const PeekWindow&) = delete;
    PeekWindow& operator=(const PeekWindow&) = delete;

    bool Create(HINSTANCE instance) noexcept;
    // `others` : fenêtres à représenter par un contour. L'aperçu est placé juste
    // sous `below` pour ne pas le recouvrir. Sans cible (nullptr), il montre le
    // bureau.
    void Show(HWND target, const std::vector<HWND>& others, HWND below) noexcept;
    // Disparaît en fondu, comme sous Windows 7. Dès le début, les clics vont aux
    // fenêtres du dessous.
    void Hide() noexcept;

private:
    void HideNow() noexcept;
    void LetClicksThrough(bool through) noexcept;
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    HWND CreateLayer(HINSTANCE instance) noexcept;
    void Paint(int width, int height) noexcept;
    void StartFade() noexcept;
    void StepFade() noexcept;
    void ApplyOpacity() noexcept;

    HWND backdrop_ = nullptr;
    HWND overlay_ = nullptr;
    CompositionSurface backdropSurface_;
    CompositionSurface overlaySurface_;
    DwmThumbnail desktop_;
    DwmThumbnail target_;
    Rect desktopRect_;
    Rect desktopSource_;  // zone de travail, en coordonnées de la fenêtre du bureau
    bool hasDesktopSource_ = false;
    Rect targetRect_;
    std::vector<PeekSheet> sheets_;  // de l'arrière vers l'avant
    Rect screenRect_;                // l'écran, en coordonnées de l'aperçu
    float progress_ = 0.0f;          // fondu : 0 invisible, 1 en place
    ULONGLONG steppedAt_ = 0;
    bool visible_ = false;
    bool closing_ = false;
};

}  // namespace seventaskbar
