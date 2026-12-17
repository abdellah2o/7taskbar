#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "app_ids.h"
#include "appbar/native_taskbar.h"
#include "appbar/watchdog.h"
#include "core/command_line.h"
#include "core/startup_report.h"
#include "shell/journal.h"
#include "shell/startup.h"
#include "ui/bar_window.h"
#include "ui/settings_window.h"
#include "win/handles.h"

namespace {

using seventaskbar::Command;
using seventaskbar::CommandLine;
using seventaskbar::UniqueHandle;

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitBadArguments = 2;

constexpr DWORD kCloseTimeoutMs = 5000;
// À l'ouverture de session, la barre de Windows peut ne pas exister encore.
constexpr int kShellWaitAttempts = 240;
constexpr DWORD kShellWaitDelayMs = 250;
constexpr int kActivateAttempts = 20;
constexpr DWORD kActivateDelayMs = 500;

std::int64_t FileTimeMs(const FILETIME& time) noexcept {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart / 10000);
}

std::int64_t NowMs() noexcept {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return FileTimeMs(now);
}

std::optional<std::int64_t> ProcessStartMs(HANDLE process) noexcept {
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(process, &creation, &exit, &kernel, &user)) {
        return std::nullopt;
    }
    return FileTimeMs(creation);
}

std::int64_t MillisecondsSinceLaunch() noexcept {
    const std::optional<std::int64_t> start = ProcessStartMs(GetCurrentProcess());
    return start ? NowMs() - *start : 0;
}

// État de l'écran avant que 7taskbar n'y touche, pour le journal.
seventaskbar::StartupReport ObserveScreen() noexcept {
    seventaskbar::StartupReport report;
    report.nativeAutoHide = seventaskbar::native_taskbar::IsAutoHide();
    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        report.workAreaBottom = work.bottom;
    }
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &info)) {
        report.screenBottom = info.rcMonitor.bottom;
    }
    DWORD explorerId = 0;
    if (const HWND native = seventaskbar::native_taskbar::FindNative()) {
        GetWindowThreadProcessId(native, &explorerId);
    }
    const UniqueHandle explorer(
        explorerId ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, explorerId)
                   : nullptr);
    const std::optional<std::int64_t> ourStart = ProcessStartMs(GetCurrentProcess());
    if (explorer && ourStart) {
        if (const std::optional<std::int64_t> started = ProcessStartMs(explorer.get())) {
            report.explorerAgeMs = *ourStart - *started;
        }
    }
    return report;
}

struct LocalMemoryFreer {
    void operator()(void* memory) const noexcept { LocalFree(memory); }
};

CommandLine ReadCommandLine() {
    int count = 0;
    const std::unique_ptr<LPWSTR[], LocalMemoryFreer> argv(
        CommandLineToArgvW(GetCommandLineW(), &count));
    if (!argv) {
        return {};
    }
    std::vector<std::wstring_view> args;
    for (int i = 1; i < count; ++i) {
        args.emplace_back(argv[i]);
    }
    return seventaskbar::ParseCommandLine(args);
}

// Ferme l'instance en cours, de force si elle ne répond pas.
void StopRunningInstance() noexcept {
    const HWND window = FindWindowW(seventaskbar::kBarWindowClass, nullptr);
    if (!window) {
        return;
    }
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    const UniqueHandle process(
        OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, processId));
    PostMessageW(window, WM_CLOSE, 0, 0);
    if (process && WaitForSingleObject(process.get(), kCloseTimeoutMs) != WAIT_OBJECT_0) {
        TerminateProcess(process.get(), kExitError);
        WaitForSingleObject(process.get(), kCloseTimeoutMs);
    }
}

int RunBar(HINSTANCE instance) noexcept {
    const UniqueHandle mutex(
        CreateMutexW(nullptr, FALSE, seventaskbar::kInstanceMutexName));
    if (!mutex) {
        return kExitError;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return kExitOk;
    }

    // Nécessaire aux icônes et aux bureaux virtuels ; libéré après la barre.
    const struct ComApartment {
        const HRESULT result = CoInitializeEx(
            nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        ~ComApartment() {
            if (SUCCEEDED(result)) {
                CoUninitialize();
            }
        }
    } com;
    if (FAILED(com.result)) {
        return kExitError;
    }

    for (int attempt = 0;
         attempt < kShellWaitAttempts && !seventaskbar::native_taskbar::FindNative();
         ++attempt) {
        Sleep(kShellWaitDelayMs);
    }

    seventaskbar::StartupReport report = ObserveScreen();
    seventaskbar::BarWindow bar;
    if (!bar.Create(instance)) {
        return kExitError;
    }
    // Place réservée dès la création si la barre native n'en réservait aucune ;
    // sinon à l'activation (compté alors au moment où elle s'achève).
    if (report.nativeAutoHide) {
        report.reservedAfterMs = MillisecondsSinceLaunch();
    }
    // Sans filet de sécurité, on ne touche pas à la barre native.
    bool activated = seventaskbar::watchdog::Start();
    if (activated) {
        // Lancée dès l'ouverture de session, la barre peut arriver avant que
        // l'Explorateur réponde : quelques nouvelles tentatives.
        activated = bar.Activate();
        for (int attempt = 0; !activated && attempt < kActivateAttempts; ++attempt) {
            Sleep(kActivateDelayMs);
            activated = bar.Activate();
        }
    }
    if (!activated) {
        MessageBoxW(nullptr,
                    L"7taskbar n'a pas pu démarrer. La barre des tâches de Windows "
                    L"n'a pas été remplacée.",
                    L"7taskbar", MB_ICONERROR | MB_OK);
        return kExitError;
    }
    report.activatedAfterMs = MillisecondsSinceLaunch();
    if (!report.nativeAutoHide) {
        report.reservedAfterMs = report.activatedAfterMs;
    }
    seventaskbar::WriteJournal(seventaskbar::FormatStartupReport(report));
    // Ancienne inscription par la clé Run : remplacée par la tâche planifiée,
    // lancée plus tôt.
    if (seventaskbar::startup::MigrateFromRunKey()) {
        seventaskbar::WriteJournal(
            L"Démarrage avec Windows : entrée Run remplacée par une tâche planifiée");
    }

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        // Tab, Entrée et Échap dans la fenêtre des paramètres.
        if (seventaskbar::SettingsWindow::PreTranslate(&message)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    try {
        const CommandLine commandLine = ReadCommandLine();
        switch (commandLine.command) {
            case Command::Run:
                return RunBar(instance);
            case Command::Restore: {
                StopRunningInstance();
                namespace native = seventaskbar::native_taskbar;
                return native::Restore() && native::ReapplyLastRestored() ? kExitOk
                                                                          : kExitError;
            }
            case Command::EnableStartup:
                return seventaskbar::startup::SetEnabled(true) ? kExitOk : kExitError;
            case Command::DisableStartup:
                return seventaskbar::startup::SetEnabled(false) ? kExitOk : kExitError;
            case Command::Settings: {
                // Dans la barre déjà lancée : ce processus lui cède le premier plan.
                const HWND bar = FindWindowW(seventaskbar::kBarWindowClass, nullptr);
                if (!bar) {
                    MessageBoxW(nullptr, L"7taskbar n'est pas lancé.", L"7taskbar",
                                MB_ICONINFORMATION | MB_OK);
                    return kExitError;
                }
                AllowSetForegroundWindow(ASFW_ANY);
                return PostMessageW(bar, seventaskbar::kShowSettingsMessage, 0, 0) ? kExitOk
                                                                                    : kExitError;
            }
            case Command::Invalid:
                break;
        }
        return kExitBadArguments;
    } catch (...) {
        return kExitError;
    }
}
