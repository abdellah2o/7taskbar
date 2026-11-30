#include "shell/startup.h"

#include <windows.h>

#include <string>

namespace seventaskbar::startup {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"7taskbar";

}  // namespace

bool IsEnabled() noexcept {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr,
                        nullptr, nullptr) == ERROR_SUCCESS;
}

bool SetEnabled(bool enabled) noexcept {
    if (!enabled) {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName);
        return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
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
