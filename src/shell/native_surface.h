#pragma once

#include <windows.h>

#include "core/native_reveal.h"

namespace seventaskbar {

// Ce qu'est cette fenêtre pour la barre de Windows. Le menu ouvert par le programme
// de la fenêtre compte aussi : une icône d'application met au premier plan une
// fenêtre invisible, puis montre son menu.
NativeSurface NativeSurfaceOf(HWND window) noexcept;

// La barre de Windows ou l'un de ses menus, sans compter ceux des applications.
bool IsNativeWindow(HWND window) noexcept;

// Même question pour la fenêtre au premier plan (`window` peut être nul), déjà
// reconnue comme `surface`.
RevealFocus RevealFocusOf(HWND window, NativeSurface surface) noexcept;

// Pour nos menus qui ne prennent pas le premier plan : signale qu'un menu de Windows,
// ou sa barre, vient de le prendre depuis leur ouverture.
class NativeMenuWatch {
public:
    void Start() noexcept { last_ = GetForegroundWindow(); }
    bool Opened() noexcept;

private:
    HWND last_ = nullptr;
};

}  // namespace seventaskbar
