#pragma once

#include <windows.h>

namespace seventaskbar {

// Clic sur le bouton de `window`. `active` : la fenêtre est celle du bouton actif.
void ClickTaskWindow(HWND window, bool active) noexcept;

void MinimizeWindow(HWND window) noexcept;
// Demande la fermeture, comme le bouton de fermeture de la fenêtre.
void CloseTaskWindow(HWND window) noexcept;

}  // namespace seventaskbar
