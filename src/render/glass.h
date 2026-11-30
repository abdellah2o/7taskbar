#pragma once

#include <windows.h>

namespace seventaskbar {

// Active le flou derrière la fenêtre. Repose sur l'API non documentée
// SetWindowCompositionAttribute ; renvoie false si elle est absente ou refuse.
bool EnableBlurBehind(HWND window) noexcept;

}  // namespace seventaskbar
