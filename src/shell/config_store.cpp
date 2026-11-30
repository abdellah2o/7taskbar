#include "shell/config_store.h"

#include <shlobj.h>

#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "win/handles.h"

namespace seventaskbar {
namespace {

constexpr DWORD kMaxConfigBytes = 1024 * 1024;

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
    const HANDLE raw =
        CreateFileW(path.c_str(), GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const UniqueHandle file(raw);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size) || size.QuadPart > kMaxConfigBytes) {
        return std::nullopt;
    }
    std::string text(static_cast<std::size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!text.empty() && !ReadFile(file.get(), text.data(),
                                   static_cast<DWORD>(text.size()), &read, nullptr)) {
        return std::nullopt;
    }
    text.resize(read);
    // Marque d'ordre des octets ajoutée par certains éditeurs.
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3);
    }
    return text;
}

// Écriture dans un fichier temporaire puis renommage.
bool WriteText(const std::filesystem::path& path, const std::string& text) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return false;
    }
    std::filesystem::path temporary = path;
    temporary += L".tmp";
    {
        const HANDLE raw = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (raw == INVALID_HANDLE_VALUE) {
            return false;
        }
        const UniqueHandle file(raw);
        DWORD written = 0;
        if (!WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written,
                       nullptr) ||
            written != text.size() || !FlushFileBuffers(file.get())) {
            return false;
        }
    }
    return MoveFileExW(temporary.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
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
