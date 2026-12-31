#pragma once

#include <windows.h>

#include <functional>

#include "core/geometry.h"
#include "render/flyout_paint.h"
#include "render/surface.h"

namespace seventaskbar {

// Bouton « Masquer » : une petite fenêtre à nous, posée sur la barre de Windows quand
// elle est remontée (rien n'est ajouté dans la barre elle-même). Elle la suit quand
// elle glisse et disparaît avec elle. Elle ne prend le premier plan que quand on clique
// dessus : c'est ce qui ferme les menus de Windows, qui refusent de le céder autrement.
class NativeHideButton {
public:
    NativeHideButton() = default;
    ~NativeHideButton();
    NativeHideButton(const NativeHideButton&) = delete;
    NativeHideButton& operator=(const NativeHideButton&) = delete;

    bool Create(HINSTANCE instance, std::function<void()> clicked) noexcept;
    // Se place sur la barre `native`, dont `bar` est le rectangle à l'écran, et passe
    // devant elle. Se met au-dessus de son bord (voir PlaceHideButton) si le menu `menu`
    // est ouvert, ou si Windows a mis sa barre devant toutes les fenêtres ordinaires.
    // Renvoie true si elle a bougé depuis la fois d'avant.
    bool Follow(HWND native, const Rect& bar, const Rect* menu) noexcept;
    void Hide() noexcept;
    HWND window() const noexcept { return window_; }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                                       LPARAM lParam) noexcept;
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void SetState(bool hover, bool pressed) noexcept;
    void Redraw() noexcept;

    HWND window_ = nullptr;
    std::function<void()> clicked_;
    CompositionSurface surface_;
    GlowText text_;
    Rect place_;
    int dpi_ = 96;
    bool visible_ = false;
    bool tab_ = false;  // en languette sur le bord de la barre
    bool hover_ = false;
    bool pressed_ = false;
};

}  // namespace seventaskbar
