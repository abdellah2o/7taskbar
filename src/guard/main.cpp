// 7taskbar-garde.exe : rétablit la barre des tâches de Windows quand 7taskbar
// disparaît sans l'avoir fait. C'est un programme à part, au nom différent, pour
// qu'un arrêt de « 7taskbar » (Gestionnaire des tâches, taskkill /IM) ne
// l'emporte pas avec lui. Usage interne :
//   --launch <processus>  lance la surveillance puis se termine aussitôt ;
//   --watch <processus>   surveille.

#include <windows.h>

#include <shellapi.h>

#include <memory>
#include <string>
#include <string_view>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "core/command_line.h"
#include "win/handles.h"
#include "win/process.h"

namespace {

using seventaskbar::UniqueHandle;

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitBadArguments = 2;
// L'Explorateur peut être en train de redémarrer au moment de restaurer.
constexpr int kRestoreAttempts = 60;
constexpr DWORD kRestoreRetryDelayMs = 500;

struct LocalMemoryFreer {
    void operator()(void* memory) const noexcept { LocalFree(memory); }
};

int Launch(std::wstring_view processId) {
    PROCESS_INFORMATION process{};
    if (!seventaskbar::StartDetached(seventaskbar::ModulePath(),
                                     L"--watch " + std::wstring(processId), process)) {
        return kExitError;
    }
    const UniqueHandle child(process.hProcess);
    const UniqueHandle thread(process.hThread);
    return kExitOk;
}

int Watch(DWORD processId, std::wstring_view processText) {
    // La barre attend notre signal : son identifiant ne peut pas encore avoir été
    // réattribué à un autre processus.
    const UniqueHandle watched(OpenProcess(SYNCHRONIZE, FALSE, processId));
    if (!watched) {
        return kExitError;
    }
    {
        const std::wstring name =
            seventaskbar::kGuardReadyEventPrefix + std::wstring(processText);
        const UniqueHandle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str()));
        if (!ready || !SetEvent(ready.get())) {
            return kExitError;
        }
    }
    if (WaitForSingleObject(watched.get(), INFINITE) != WAIT_OBJECT_0) {
        return kExitError;
    }
    namespace native = seventaskbar::native_taskbar;
    for (int attempt = 0; attempt < kRestoreAttempts; ++attempt) {
        // Une nouvelle instance a pris le relais : c'est elle qui restaurera.
        const UniqueHandle successor(
            OpenMutexW(SYNCHRONIZE, FALSE, seventaskbar::kInstanceMutexName));
        if (successor || !native::HasSavedState() || native::Restore()) {
            return kExitOk;
        }
        Sleep(kRestoreRetryDelayMs);
    }
    return kExitError;
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    try {
        int count = 0;
        const std::unique_ptr<LPWSTR[], LocalMemoryFreer> argv(
            CommandLineToArgvW(GetCommandLineW(), &count));
        if (!argv || count != 3) {
            return kExitBadArguments;
        }
        const std::wstring_view mode = argv[1];
        const std::wstring_view processText = argv[2];
        const auto processId = seventaskbar::ParseProcessId(processText);
        if (!processId) {
            return kExitBadArguments;
        }
        if (mode == L"--launch") {
            return Launch(processText);
        }
        if (mode == L"--watch") {
            return Watch(*processId, processText);
        }
        return kExitBadArguments;
    } catch (...) {
        return kExitError;
    }
}
