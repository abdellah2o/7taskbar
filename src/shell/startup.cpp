#include "shell/startup.h"

#include <windows.h>

#include <cstdint>
#include <string>

#include "core/startup_approved.h"

namespace seventaskbar::startup {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Choix fait dans le Gestionnaire des tâches (voir core/startup_approved.h).
constexpr wchar_t kApprovedKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t kValueName[] = L"7taskbar";

bool Deleted(LSTATUS status) noexcept {
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

}  // namespace

bool IsEnabled() noexcept {
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, nullptr,
                     nullptr) != ERROR_SUCCESS) {
        return false;
    }
    std::uint8_t approved[64] = {};
    DWORD size = sizeof(approved);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName,
                                        RRF_RT_REG_BINARY, nullptr, approved, &size);
    if (status != ERROR_SUCCESS) {
        return true;  // pas de choix enregistré (ou illisible) : active
    }
    return StartupApprovedAllows(approved, size);
}

bool SetEnabled(bool enabled) noexcept {
    // Le choix du Gestionnaire des tâches est oublié dans les deux cas : sans
    // valeur, une entrée est active.
    const bool approvedCleared =
        Deleted(RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName));
    if (!enabled) {
        return Deleted(RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName)) &&
               approvedCleared;
    }
    if (!approvedCleared) {
        return false;
    }
    try {
        std::wstring path(32768, L'\0');
        const DWORD length =
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0 || length >= path.size()) {
            return false;
        }
        path.resize(length);
        const std::wstring command = L"\"" + path + L"\"";
        return RegSetKeyValueW(
                   HKEY_CURRENT_USER, kRunKey, kValueName, REG_SZ, command.c_str(),
                   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) ==
               ERROR_SUCCESS;
    } catch (...) {
        return false;
    }
}

}  // namespace seventaskbar::startup
