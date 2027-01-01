#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/tray_icons.h"

namespace seventaskbar {

// Une icône de notification telle qu'elle est enregistrée sur disque, pour la
// reprendre quand 7taskbar est relancé : beaucoup d'applications ne la redéposent
// pas d'elles-mêmes.
struct SavedTrayIcon {
    TrayEntry entry;  // `key` n'est pas enregistrée
    // Propriétaire de la fenêtre au dépôt. Windows réutilise les numéros de fenêtre
    // et de processus : l'heure de création du processus lève le doute.
    std::uint32_t process = 0;
    std::uint64_t processStarted = 0;  // 0 : illisible (service de Windows)
    // Image en pixels BGRA à alpha prémultiplié ; 0 x 0 si l'icône n'en a pas.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels;
};

// Taille maximale d'un fichier valide : en-tête, puis kMaxTrayIcons icônes avec une
// infobulle et une image aux tailles maximales.
inline constexpr std::size_t kTraySnapshotHeaderBytes = 12;
inline constexpr std::size_t kTraySnapshotIconBytes = 60;  // hors infobulle et image
inline constexpr std::size_t kMaxTraySnapshotBytes =
    kTraySnapshotHeaderBytes +
    kMaxTrayIcons * (kTraySnapshotIconBytes + kTrayTipChars * 2 +
                     std::size_t{kMaxTrayIconPixels} * kMaxTrayIconPixels * 4);

// Les icônes hors limites (il ne devrait pas y en avoir) ne sont pas écrites.
std::string SerializeTrayIcons(const std::vector<SavedTrayIcon>& icons);

// Le fichier a pu être abîmé ou modifié : au moindre écart, nullopt et rien n'est
// repris. Un numéro de message que les clics ne peuvent pas utiliser devient 0.
std::optional<std::vector<SavedTrayIcon>> ParseTrayIcons(std::string_view data);

}  // namespace seventaskbar
