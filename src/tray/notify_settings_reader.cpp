#include "tray/notify_settings_reader.h"

#include <windows.h>

#include <objbase.h>
#include <shlobj.h>

#include <memory>
#include <string>

namespace seventaskbar {
namespace {

constexpr wchar_t kSettingsKey[] = L"Control Panel\\NotifyIconSettings";

struct KeyCloser {
    void operator()(HKEY key) const noexcept { RegCloseKey(key); }
};
using UniqueKey = std::unique_ptr<std::remove_pointer_t<HKEY>, KeyCloser>;

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};

std::optional<std::wstring> ReadString(HKEY key, const wchar_t* name) {
    DWORD size = 0;
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) !=
            ERROR_SUCCESS ||
        size < sizeof(wchar_t)) {
        return std::nullopt;
    }
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, text.data(), &size) !=
        ERROR_SUCCESS) {
        return std::nullopt;
    }
    text.resize(wcsnlen(text.c_str(), text.size()));
    return text;
}

std::optional<DWORD> ReadDword(HKEY key, const wchar_t* name) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &size) !=
        ERROR_SUCCESS) {
        return std::nullopt;
    }
    return value;
}

// « {GUID}\reste » : le GUID désigne un dossier connu (Program Files, System32...).
std::wstring ExpandKnownFolder(const std::wstring& raw) {
    if (raw.size() < 39 || raw[0] != L'{' || raw[37] != L'}') {
        return raw;
    }
    KNOWNFOLDERID id{};
    if (FAILED(CLSIDFromString(raw.substr(0, 38).c_str(), &id))) {
        return raw;
    }
    PWSTR folder = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &folder);
    const std::unique_ptr<wchar_t, CoTaskMemFreer> owned(folder);
    if (FAILED(hr) || !folder) {
        return raw;
    }
    return std::wstring(folder) + raw.substr(38);
}

}  // namespace

std::vector<NotifySetting> ReadNotifySettings() {
    std::vector<NotifySetting> settings;
    HKEY raw = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &raw) != ERROR_SUCCESS) {
        return settings;
    }
    const UniqueKey root(raw);
    for (DWORD index = 0;; ++index) {
        wchar_t name[256];
        DWORD length = static_cast<DWORD>(std::size(name));
        const LSTATUS status =
            RegEnumKeyExW(root.get(), index, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (status != ERROR_SUCCESS) {
            continue;
        }
        HKEY child = nullptr;
        if (RegOpenKeyExW(root.get(), name, 0, KEY_READ, &child) != ERROR_SUCCESS) {
            continue;
        }
        const UniqueKey entry(child);
        const std::optional<std::wstring> path = ReadString(entry.get(), L"ExecutablePath");
        if (!path) {
            continue;
        }
        NotifySetting setting;
        setting.path = ExpandKnownFolder(*path);
        if (const auto uid = ReadDword(entry.get(), L"UID")) {
            setting.uid = *uid;
        }
        if (const auto guid = ReadString(entry.get(), L"IconGuid")) {
            setting.guid = ParseGuidBytes(*guid);
        }
        setting.promoted = ReadDword(entry.get(), L"IsPromoted").value_or(0) != 0;
        settings.push_back(std::move(setting));
    }
    return settings;
}

}  // namespace seventaskbar
