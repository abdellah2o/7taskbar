#include "appbar/watchdog.h"

#include <windows.h>

#include <filesystem>
#include <string>

#include "app_ids.h"
#include "win/handles.h"
#include "win/process.h"

namespace seventaskbar::watchdog {
namespace {

constexpr DWORD kReadyTimeoutMs = 5000;

bool StartImpl() {
    const std::wstring self = ModulePath();
    if (self.empty()) {
        return false;
    }
    const std::wstring guard =
        (std::filesystem::path(self).parent_path() / kGuardExecutable).wstring();
    const std::wstring id = std::to_wstring(GetCurrentProcessId());
    const UniqueHandle ready(
        CreateEventW(nullptr, TRUE, FALSE, (kGuardReadyEventPrefix + id).c_str()));
    if (!ready) {
        return false;
    }

    // Un intermédiaire lance la surveillance puis se termine aussitôt. Elle
    // n'est ainsi plus dans notre arbre de processus : « Fin de tâche » dans le
    // Gestionnaire des tâches ne l'arrête pas avec la barre.
    PROCESS_INFORMATION process{};
    if (!StartDetached(guard, L"--launch " + id, process)) {
        return false;
    }
    const UniqueHandle launcher(process.hProcess);
    const UniqueHandle thread(process.hThread);
    DWORD exitCode = 1;
    if (WaitForSingleObject(launcher.get(), kReadyTimeoutMs) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(launcher.get(), &exitCode) || exitCode != 0) {
        return false;
    }
    return WaitForSingleObject(ready.get(), kReadyTimeoutMs) == WAIT_OBJECT_0;
}

}  // namespace

bool Start() noexcept {
    try {
        return StartImpl();
    } catch (...) {
        return false;
    }
}

}  // namespace seventaskbar::watchdog
