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

// Contrôle peu coûteux, fait plusieurs fois par seconde : le contenu a été
// vérifié à l'écriture.
bool StateFileExists() noexcept {
    try {
        static const std::filesystem::path path = StatePath();
        return !path.empty() &&
               GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    } catch (...) {
        return false;
    }
}

std::filesystem::path LastRestoredPath(const std::filesystem::path& statePath) {
    return statePath.parent_path() / L"native-taskbar.last";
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
    const DirectShellCall direct;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    return static_cast<UINT>(SHAppBarMessage(ABM_GETSTATE, &data));
}

// Prochaine fenêtre de cette classe qui n'est pas à nous.
HWND NextForeignWindow(HWND after, const wchar_t* className) noexcept {
    HWND window = after;
    do {
        window = FindWindowExW(nullptr, window, className, nullptr);
    } while (window && GetPropW(window, kOwnWindowProperty));
    return window;
}

void ApplyAppBarState(UINT state) noexcept {
    const DirectShellCall direct;
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = FindNative();
    data.lParam = static_cast<LPARAM>(state);
    SHAppBarMessage(ABM_SETSTATE, &data);
}

void ShowTaskbarWindows(const wchar_t* className, int command) noexcept {
    HWND window = nullptr;
    while ((window = NextForeignWindow(window, className)) != nullptr) {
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

HWND FindNative() noexcept { return NextForeignWindow(nullptr, kPrimaryClass); }

bool IsAutoHide() noexcept { return (QueryAppBarState() & ABS_AUTOHIDE) != 0; }

DirectShellCall::DirectShellCall() noexcept {
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, kPrimaryClass, nullptr)) != nullptr) {
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        if (process == GetCurrentProcessId() && GetPropW(window, kOwnWindowProperty)) {
            // Tout en bas : FindWindow trouve alors la vraie barre en premier.
            lowered_ = window;
            SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            return;
        }
    }
}

DirectShellCall::~DirectShellCall() {
    if (lowered_) {
        SetWindowPos(lowered_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

bool HasSavedState() noexcept {
    try {
        const std::filesystem::path path = StatePath();
        return !path.empty() && ReadState(path).has_value();
    } catch (...) {
        return false;
    }
}

bool ReapplyLastRestored() noexcept {
    try {
        const MutexLock lock(kStateMutexName, kStateLockTimeoutMs);
        const std::filesystem::path path = StatePath();
        if (!lock.owned() || !FindNative() || path.empty() || ReadState(path)) {
            return false;
        }
        const std::optional<RestoreState> last = ReadState(LastRestoredPath(path));
        if (!last) {
            return true;  // 7taskbar n'a jamais rien modifié
        }
        if (QueryAppBarState() != last->appBarState) {
            ApplyAppBarState(last->appBarState);
        }
        return QueryAppBarState() == last->appBarState;
    } catch (...) {
        return false;
    }
}

bool Hide() noexcept {
    try {
        const MutexLock lock(kStateMutexName, kStateLockTimeoutMs);
        if (!lock.owned() || !FindNative()) {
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

bool ShowInstead() noexcept {
    const MutexLock lock(kStateMutexName, kStateLockTimeoutMs);
    if (!lock.owned() || !FindNative() || !StateFileExists()) {
        return false;
    }
    ApplyAppBarState(QueryAppBarState() & ~static_cast<UINT>(ABS_AUTOHIDE));
    ShowAllTaskbarWindows(SW_SHOWNA);
    return true;
}

void HideWindows() noexcept {
    for (const wchar_t* className : {kPrimaryClass, kSecondaryClass}) {
        HWND window = nullptr;
        while ((window = NextForeignWindow(window, className)) != nullptr) {
            ShowWindowAsync(window, SW_HIDE);
        }
    }
}

void EnforceHidden() noexcept {
    const MutexLock lock(kStateMutexName, 0);
    if (!lock.owned() || !StateFileExists()) {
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
        if (!lock.owned() || !FindNative()) {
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
        // L'état est conservé sous un autre nom pour ReapplyLastRestored.
        return MoveFileExW(path.c_str(), LastRestoredPath(path).c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    } catch (...) {
        return false;
    }
}

}  // namespace seventaskbar::native_taskbar
