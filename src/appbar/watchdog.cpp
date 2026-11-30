#include "appbar/watchdog.h"

#include <windows.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "win/handles.h"

namespace seventaskbar::watchdog {
namespace {

constexpr DWORD kReadyTimeoutMs = 5000;
// L'Explorateur peut être en train de redémarrer au moment de restaurer.
constexpr int kRestoreAttempts = 60;
constexpr DWORD kRestoreRetryDelayMs = 500;

struct AttributeListDeleter {
    void operator()(LPPROC_THREAD_ATTRIBUTE_LIST list) const noexcept {
        DeleteProcThreadAttributeList(list);
    }
};

std::wstring ExecutablePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) {
            return {};
        }
        if (length < path.size()) {
            path.resize(length);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

std::wstring HandleText(HANDLE handle) {
    return std::to_wstring(reinterpret_cast<std::uintptr_t>(handle));
}

HANDLE HandleFromValue(std::uint64_t value) noexcept {
    return reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(value));
}

bool StartImpl() {
    HANDLE selfRaw = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(),
                         &selfRaw, SYNCHRONIZE, TRUE, 0)) {
        return false;
    }
    const UniqueHandle self(selfRaw);

    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    const UniqueHandle ready(CreateEventW(&inheritable, TRUE, FALSE, nullptr));
    if (!ready) {
        return false;
    }

    // Seuls ces deux handles sont hérités.
    std::array<HANDLE, 2> handles{self.get(), ready.get()};
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> storage(size);
    auto* rawList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(rawList, 1, 0, &size)) {
        return false;
    }
    const std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, AttributeListDeleter> list(rawList);
    if (!UpdateProcThreadAttribute(list.get(), 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   handles.data(), sizeof(HANDLE) * handles.size(),
                                   nullptr, nullptr)) {
        return false;
    }

    const std::wstring path = ExecutablePath();
    if (path.empty()) {
        return false;
    }
    std::wstring commandLine = L"\"" + path + L"\" --watchdog " + HandleText(self.get()) +
                               L" " + HandleText(ready.get());

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = list.get();

    // On essaie d'abord de sortir d'un éventuel « job » (lancement depuis un
    // IDE) pour survivre à l'arrêt de la barre ; le job peut le refuser.
    constexpr DWORD baseFlags = EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS;
    PROCESS_INFORMATION process{};
    const auto launch = [&](DWORD flags) {
        std::wstring mutableLine = commandLine;
        return CreateProcessW(path.c_str(), mutableLine.data(), nullptr, nullptr, TRUE,
                              flags, nullptr, nullptr, &startup.StartupInfo,
                              &process) != FALSE;
    };
    if (!launch(baseFlags | CREATE_BREAKAWAY_FROM_JOB) && !launch(baseFlags)) {
        return false;
    }
    const UniqueHandle processHandle(process.hProcess);
    const UniqueHandle threadHandle(process.hThread);

    const std::array<HANDLE, 2> waited{ready.get(), processHandle.get()};
    return WaitForMultipleObjects(static_cast<DWORD>(waited.size()), waited.data(), FALSE,
                                  kReadyTimeoutMs) == WAIT_OBJECT_0;
}

}  // namespace

bool Start() noexcept {
    try {
        return StartImpl();
    } catch (...) {
        return false;
    }
}

int Run(std::uint64_t parentHandle, std::uint64_t readyHandle) noexcept {
    const UniqueHandle parent(HandleFromValue(parentHandle));
    {
        const UniqueHandle ready(HandleFromValue(readyHandle));
        if (!SetEvent(ready.get())) {
            return 1;
        }
    }
    if (WaitForSingleObject(parent.get(), INFINITE) != WAIT_OBJECT_0) {
        return 1;
    }
    for (int attempt = 0; attempt < kRestoreAttempts; ++attempt) {
        // Une nouvelle instance a pris le relais : c'est elle qui restaurera.
        const UniqueHandle successor(
            OpenMutexW(SYNCHRONIZE, FALSE, kInstanceMutexName));
        if (successor || !native_taskbar::HasSavedState()) {
            return 0;
        }
        if (native_taskbar::Restore()) {
            return 0;
        }
        Sleep(kRestoreRetryDelayMs);
    }
    return 1;
}

}  // namespace seventaskbar::watchdog
