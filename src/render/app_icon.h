#pragma once

#include <windows.h>

namespace seventaskbar {

// Icône de la fenêtre des paramètres, dessinée par code : l'orbe « 7 » de
// 7taskbar et un engrenage en bas à droite. `size` : côté en pixels. À libérer
// par DestroyIcon. nullptr en cas d'échec.
HICON CreateSettingsIcon(int size) noexcept;

}  // namespace seventaskbar
