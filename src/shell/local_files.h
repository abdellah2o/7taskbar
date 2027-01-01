#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace seventaskbar {

// %LOCALAPPDATA%\7taskbar : ce qui est propre à cette machine (journal, icônes de
// notification). SEVENTASKBAR_CONFIG_DIR le remplace pour les essais. Vide en cas
// d'échec ; le dossier n'est pas créé.
std::filesystem::path LocalDataDirectory();

// Contenu entier d'un fichier ; nullopt s'il est illisible ou dépasse `maxBytes`.
std::optional<std::string> ReadWholeFile(const std::filesystem::path& path,
                                         std::size_t maxBytes);

// Écrit un fichier temporaire puis le renomme : jamais de fichier à moitié écrit
// si 7taskbar s'arrête. `durable` attend en plus que le disque ait tout reçu, pour
// survivre à une coupure de courant (plus lent).
bool ReplaceWholeFile(const std::filesystem::path& path, std::string_view content,
                      bool durable);

}  // namespace seventaskbar
