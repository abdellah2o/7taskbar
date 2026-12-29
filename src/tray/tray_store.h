#pragma once

#include <vector>

#include "core/tray_snapshot.h"

namespace seventaskbar {

// Icônes de notification enregistrées dans %LOCALAPPDATA%\7taskbar\icones.bin (ou
// SEVENTASKBAR_CONFIG_DIR s'il est défini, pour les essais).

// Fichier absent, illisible ou invalide : liste vide.
std::vector<SavedTrayIcon> LoadTrayIcons() noexcept;
bool SaveTrayIcons(const std::vector<SavedTrayIcon>& icons) noexcept;

}  // namespace seventaskbar
