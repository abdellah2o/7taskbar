#pragma once

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <vector>

#include "core/config.h"

namespace seventaskbar {

// config.json dans %APPDATA%\7taskbar, ou dans le dossier désigné par la
// variable d'environnement SEVENTASKBAR_CONFIG_DIR (pour les essais).
class ConfigStore {
public:
    ConfigStore();

    // Relit le fichier s'il a changé. Renvoie true si la configuration en
    // vigueur est différente. Un fichier invalide est ignoré : la dernière
    // configuration valide reste en place.
    bool Reload();
    const Config& config() const noexcept { return config_; }

    // Enregistre les épingles sans toucher aux autres clés. Échoue sans rien
    // écrire si le fichier existant est invalide.
    bool SavePins(const std::vector<Pin>& pins);
    // Enregistre tous les réglages (hors épingles), sans toucher aux épingles
    // ni aux clés inconnues. Échoue sans rien écrire si le fichier est invalide.
    bool SaveSettings(const Config& settings);

    // Crée le fichier avec les valeurs par défaut s'il n'existe pas.
    bool EnsureExists();
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    struct Stamp {
        std::uint64_t written = 0;
        std::uint64_t size = 0;
        friend bool operator==(const Stamp&, const Stamp&) = default;
    };
    Stamp ReadStamp() const noexcept;

    std::filesystem::path path_;
    Config config_;
    Stamp stamp_;
};

}  // namespace seventaskbar
