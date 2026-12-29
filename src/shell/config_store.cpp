#include "shell/config_store.h"

#include <shlobj.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "shell/local_files.h"

namespace seventaskbar {
namespace {

constexpr std::size_t kMaxConfigBytes = 1024 * 1024;

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};

std::filesystem::path ConfigDirectory() {
    wchar_t custom[1024];
    const DWORD length = GetEnvironmentVariableW(
        L"SEVENTASKBAR_CONFIG_DIR", custom, static_cast<DWORD>(std::size(custom)));
    if (length > 0 && length < std::size(custom)) {
        return std::filesystem::path(custom);
    }
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &raw);
    const std::unique_ptr<wchar_t, CoTaskMemFreer> folder(raw);
    return SUCCEEDED(hr) ? std::filesystem::path(folder.get()) / L"7taskbar"
                         : std::filesystem::path();
}

// nullopt si le fichier ne peut pas être lu.
std::optional<std::string> ReadText(const std::filesystem::path& path) {
    std::optional<std::string> text = ReadWholeFile(path, kMaxConfigBytes);
    // Marque d'ordre des octets ajoutée par certains éditeurs.
    if (text && text->starts_with("\xEF\xBB\xBF")) {
        text->erase(0, 3);
    }
    return text;
}

bool WriteText(const std::filesystem::path& path, const std::string& text) {
    return ReplaceWholeFile(path, text, true);
}

}  // namespace

ConfigStore::ConfigStore() {
    const std::filesystem::path directory = ConfigDirectory();
    if (!directory.empty()) {
        path_ = directory / L"config.json";
    }
}

ConfigStore::Stamp ConfigStore::ReadStamp() const noexcept {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (path_.empty() ||
        !GetFileAttributesExW(path_.c_str(), GetFileExInfoStandard, &data)) {
        return {};
    }
    const auto join = [](DWORD high, DWORD low) {
        return (static_cast<std::uint64_t>(high) << 32) | low;
    };
    return {join(data.ftLastWriteTime.dwHighDateTime, data.ftLastWriteTime.dwLowDateTime),
            join(data.nFileSizeHigh, data.nFileSizeLow)};
}

bool ConfigStore::Reload() {
    const Stamp stamp = ReadStamp();
    if (stamp == stamp_) {
        return false;
    }
    Config next;  // fichier supprimé : valeurs par défaut
    if (stamp != Stamp{}) {
        const std::optional<std::string> text = ReadText(path_);
        if (!text) {
            return false;  // verrouillé : nouvel essai au prochain passage
        }
        std::optional<Config> parsed = ParseConfig(*text);
        if (!parsed) {
            stamp_ = stamp;  // invalide : on attend la prochaine modification
            return false;
        }
        next = std::move(*parsed);
    }
    stamp_ = stamp;
    if (next == config_) {
        return false;
    }
    config_ = std::move(next);
    return true;
}

bool ConfigStore::SavePins(const std::vector<Pin>& pins) {
    if (path_.empty()) {
        return false;
    }
    std::string existing;
    if (ReadStamp() != Stamp{}) {
        std::optional<std::string> text = ReadText(path_);
        if (!text) {
            return false;
        }
        existing = std::move(*text);
    }
    const std::optional<std::string> updated = ReplacePins(existing, pins);
    if (!updated || !WriteText(path_, *updated)) {
        return false;
    }
    config_.pins = pins;
    // L'empreinte n'est pas mise à jour : la prochaine relecture reprend aussi
    // les autres clés que l'utilisateur aurait modifiées entre-temps.
    return true;
}

bool ConfigStore::SaveSettings(const Config& settings) {
    if (path_.empty()) {
        return false;
    }
    std::string existing;
    if (ReadStamp() != Stamp{}) {
        std::optional<std::string> text = ReadText(path_);
        if (!text) {
            return false;
        }
        existing = std::move(*text);
    }
    const std::optional<std::string> updated = ReplaceSettings(existing, settings);
    return updated && WriteText(path_, *updated);
}

bool ConfigStore::EnsureExists() {
    return !path_.empty() &&
           (ReadStamp() != Stamp{} || WriteText(path_, DefaultConfigText()));
}

}  // namespace seventaskbar
