#pragma once

#include <windows.h>

#include "core/geometry.h"

namespace seventaskbar {

// Enregistrement d'une fenêtre comme AppBar sur le bord bas de l'écran principal.
class AppBar {
public:
    AppBar() = default;
    ~AppBar() { Unregister(); }
    AppBar(const AppBar&) = delete;
    AppBar& operator=(const AppBar&) = delete;

    bool Register(HWND window, UINT callbackMessage) noexcept;
    void Unregister() noexcept;
    bool registered() const noexcept { return window_ != nullptr; }
    // Oublie l'enregistrement sans prévenir le système (Explorateur redémarré).
    void Forget() noexcept { window_ = nullptr; }

    // Réserve une bande de `height` pixels en bas de `monitor` et renvoie le
    // rectangle accordé. La fenêtre doit ensuite y être placée.
    Rect Reserve(const Rect& monitor, int height) noexcept;

    void NotifyActivate() noexcept;
    void NotifyPositionChanged() noexcept;

private:
    HWND window_ = nullptr;
};

}  // namespace seventaskbar
