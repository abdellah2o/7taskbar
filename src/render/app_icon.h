#pragma once

#include <windows.h>

#include <cstdint>
#include <vector>

namespace seventaskbar {

enum class AppIconKind {
    Orb,       // l'orbe bleue « 7 » : icône de l'application (7taskbar.exe)
    Settings,  // l'orbe et un engrenage : fenêtre des paramètres
};

// Icône dessinée par code, en pixels BGRA de haut en bas, alpha NON prémultiplié
// (format des icônes). `size` : côté en pixels (1 à 256). Vide en cas d'échec.
std::vector<std::uint8_t> RenderAppIcon(int size, AppIconKind kind) noexcept;

// Icône de la fenêtre des paramètres, dessinée par code : l'orbe « 7 » de
// 7taskbar et un engrenage en bas à droite. `size` : côté en pixels. À libérer
// par DestroyIcon. nullptr en cas d'échec.
HICON CreateSettingsIcon(int size) noexcept;

}  // namespace seventaskbar
