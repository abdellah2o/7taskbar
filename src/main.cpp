#include <windows.h>

#include <shellapi.h>

#include <memory>
#include <new>
#include <string_view>
#include <type_traits>
#include <vector>

#include "core/command_line.h"

namespace {

constexpr wchar_t kInstanceMutexName[] = L"Local\\7taskbar.SingleInstance";

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitBadArguments = 2;

struct HandleCloser {
    void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
};
using UniqueHandle = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleCloser>;

struct LocalMemoryFreer {
    void operator()(void* memory) const noexcept { LocalFree(memory); }
};

seventaskbar::Command ReadCommand() {
    int count = 0;
    const std::unique_ptr<LPWSTR[], LocalMemoryFreer> argv(
        CommandLineToArgvW(GetCommandLineW(), &count));
    if (!argv) {
        return seventaskbar::Command::Invalid;
    }
    std::vector<std::wstring_view> args;
    for (int i = 1; i < count; ++i) {
        args.emplace_back(argv[i]);
    }
    return seventaskbar::ParseCommandLine(args);
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    try {
        switch (ReadCommand()) {
            case seventaskbar::Command::Invalid:
                return kExitBadArguments;
            case seventaskbar::Command::Restore:
                // M0 ne modifie rien dans Windows : il n'y a rien à restaurer.
                // La restauration de la barre native arrive avec M1.
                return kExitOk;
            case seventaskbar::Command::Run:
                break;
        }

        const UniqueHandle instance(CreateMutexW(nullptr, FALSE, kInstanceMutexName));
        if (!instance) {
            return kExitError;
        }
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            return kExitOk;
        }

        // La barre elle-même (AppBar, rendu) arrive avec M1.
        return kExitOk;
    } catch (const std::bad_alloc&) {
        return kExitError;
    }
}
