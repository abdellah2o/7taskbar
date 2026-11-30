#include "appbar/native_taskbar.h"

#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

#include "app_ids.h"
#include "core/restore_state.h"
#include "win/handles.h"

namespace seventaskbar::native_taskbar {
namespace {

constexpr DWORD kStateLockTimeoutMs = 5000;
constexpr wchar_t kPrimaryClass[] = L"Shell_TrayWnd";
constexpr wchar_t kSecondaryClass[] = L"Shell_SecondaryTrayWnd";

struct CoTaskMemFreer {
    void operator()(wchar_t* memory) const noexcept { CoTaskMemFree(memory); }
};

// %LOCALAPPDATA%\7taskbar\native-taskbar.state : propre à cette machine.
std::filesystem::path StatePath() {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw);
    const std::unique_ptr<wchar_t, CoTaskMemFreer> folder(raw);
    if (FAILED(hr)) {
        return {};
    }
    return std::filesystem::path(folder.get()) / L"7taskbar" / L"native-taskbar.state";
}

std::optional<RestoreState> ReadState(const std::filesystem::path& path) {
    const HANDLE raw = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const UniqueHandle file(raw);
    char buffer[128] = {};
    DWORD read = 0;
    if (!ReadFile(file.get(), buffer, sizeof(buffer), &read, nullptr)) {
        return std::nullopt;
    }
    return ParseRestoreState({buffer, read});
}

// Écriture dans un fichier temporaire puis renommage : pas d'état à moitié écrit.
bool WriteState(const std::filesystem::path& path, const RestoreState& state) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return false;
    }
    std::filesystem::path temporary = path;
    temporary += L".tmp";
    const std::string text = SerializeRestoreState(state);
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

UINT QueryAppBarState() noexcept {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    return static_cast<UINT>(SHAppBarMessage(ABM_GETSTATE, &data));
}

void ApplyAppBarState(UINT state) noexcept {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = FindWindowW(kPrimaryClass, nullptr);
    data.lParam = static_cast<LPARAM>(state);
    SHAppBarMessage(ABM_SETSTATE, &data);
}

void ShowTaskbarWindows(const wchar_t* className, int command) noexcept {
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, className, nullptr)) != nullptr) {
        const bool visible = IsWindowVisible(window) != FALSE;
        if (visible != (command != SW_HIDE)) {
            ShowWindow(window, command);
        }
    }
}

void ShowAllTaskbarWindows(int command) noexcept {
    ShowTaskbarWindows(kPrimaryClass, command);
    ShowTaskbarWindows(kSecondaryClass, command);
}

}  // namespace

bool HasSavedState() noexcept {
    try {
        const std::filesystem::path path = StatePath();
        return !path.empty() && ReadState(path).has_value();
    } catch (...) {
        return false;
    }
}

bool Hide() noexcept {
    try {
        const MutexLock lock(kStateMutexName, kStateLockTimeoutMs);
        if (!lock.owned() || !FindWindowW(kPrimaryClass, nullptr)) {
            return false;
        }
        const std::filesystem::path path = StatePath();
        if (path.empty()) {
            return false;
        }
        const std::optional<RestoreState> saved = ReadState(path);
        const RestoreState original =
            ChooseOriginalState(saved, RestoreState{QueryAppBarState() & 3u});
        if (!saved && !WriteState(path, original)) {
            return false;
        }
        ApplyAppBarState(original.appBarState | ABS_AUTOHIDE);
        ShowAllTaskbarWindows(SW_HIDE);
        return true;
    } catch (...) {
        return false;
    }
}

void EnforceHidden() noexcept {
    const MutexLock lock(kStateMutexName, 0);
    if (!lock.owned() || !HasSavedState()) {
        return;
    }
    const UINT state = QueryAppBarState();
    if ((state & ABS_AUTOHIDE) == 0) {
        ApplyAppBarState(state | ABS_AUTOHIDE);
    }
    ShowAllTaskbarWindows(SW_HIDE);
}

bool Restore() noexcept {
    try {
        const MutexLock lock(kStateMutexName, kStateLockTimeoutMs);
        if (!lock.owned() || !FindWindowW(kPrimaryClass, nullptr)) {
            return false;
        }
        ShowAllTaskbarWindows(SW_SHOWNA);

        const std::filesystem::path path = StatePath();
        if (path.empty()) {
            return false;
        }
        const std::optional<RestoreState> saved = ReadState(path);
        if (!saved) {
            // Rien d'enregistré (ou fichier illisible) : on ne devine pas les
            // réglages de l'utilisateur.
            return true;
        }
        ApplyAppBarState(saved->appBarState);
        if (QueryAppBarState() != saved->appBarState) {
            return false;
        }
        std::error_code error;
        std::filesystem::remove(path, error);
        return !error;
    } catch (...) {
        return false;
    }
}

}  // namespace seventaskbar::native_taskbar
