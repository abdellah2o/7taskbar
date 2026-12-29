#include "tray/tray_store.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include "shell/local_files.h"

namespace seventaskbar {
namespace {

std::filesystem::path StorePath() {
    const std::filesystem::path directory = LocalDataDirectory();
    return directory.empty() ? directory : directory / L"icones.bin";
}

}  // namespace

std::vector<SavedTrayIcon> LoadTrayIcons() noexcept {
    try {
        const std::filesystem::path path = StorePath();
        if (!path.empty()) {
            if (const std::optional<std::string> data =
                    ReadWholeFile(path, kMaxTraySnapshotBytes)) {
                if (std::optional<std::vector<SavedTrayIcon>> icons = ParseTrayIcons(*data)) {
                    return std::move(*icons);
                }
            }
        }
    } catch (...) {
    }
    return {};
}

bool SaveTrayIcons(const std::vector<SavedTrayIcon>& icons) noexcept {
    try {
        const std::filesystem::path path = StorePath();
        // Sans attendre le disque : ce fichier ne sert plus à rien après un
        // redémarrage de Windows, et la barre ne doit pas être retenue.
        return !path.empty() && ReplaceWholeFile(path, SerializeTrayIcons(icons), false);
    } catch (...) {
        return false;
    }
}

}  // namespace seventaskbar
