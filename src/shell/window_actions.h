#pragma once

#include <windows.h>

namespace seventaskbar {

// Clic sur le bouton de `window`. `active` : la fenêtre est celle du bouton actif.
void ClickTaskWindow(HWND window, bool active) noexcept;

}  // namespace seventaskbar
