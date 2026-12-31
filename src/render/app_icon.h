#pragma once

#include <windows.h>

#include <cstdint>
#include <vector>

namespace seventaskbar {

enum class AppIconKind {
    Orb,       // l'orbe bleue « 7 » : icône de l'application (7taskbar.exe)
    Settings,  // l'orbe et un engrenage : fenêtre des paramètres
    HideNative,  // une flèche vers le bas : masquer la barre de Windows
};

// Icône dessinée par code, en pixels BGRA de haut en bas, alpha NON prémultiplié
// (format des icônes). `size` : côté en pixels (1 à 256). Vide en cas d'échec.
std::vector<std::uint8_t> RenderAppIcon(int size, AppIconKind kind) noexcept;

// La même, prête pour une fenêtre. À libérer par DestroyIcon. nullptr en cas d'échec.
HICON CreateAppIcon(int size, AppIconKind kind) noexcept;

}  // namespace seventaskbar
