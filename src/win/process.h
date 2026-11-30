#pragma once

#include <windows.h>

#include <string>

namespace seventaskbar {

// Chemin complet de l'exécutable en cours, ou vide.
inline std::wstring ModulePath() {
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

// Lance `path arguments` sans rien lui transmettre : ni console, ni handles. On
// essaie d'abord de sortir d'un éventuel « job » (lancement depuis un IDE) pour
// survivre à l'arrêt de l'appelant ; le job peut le refuser.
inline bool StartDetached(const std::wstring& path, const std::wstring& arguments,
                          PROCESS_INFORMATION& process) {
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    const auto launch = [&](DWORD flags) {
        std::wstring commandLine = L"\"" + path + L"\" " + arguments;
        return CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                              flags, nullptr, nullptr, &startup, &process) != FALSE;
    };
    return launch(DETACHED_PROCESS | CREATE_BREAKAWAY_FROM_JOB) ||
           launch(DETACHED_PROCESS);
}

}  // namespace seventaskbar
