// Essais de l'hôte de la zone de notification avec de vraies fenêtres et de vrais
// messages. Tout se passe sur un bureau Windows séparé et invisible : la barre des
// tâches de la session et 7taskbar, s'il tourne, ne voient rien.

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "core/tray_protocol.h"
#include "tray/tray_host.h"

using namespace seventaskbar;

namespace {

int failures = 0;

void Check(bool condition, const char* name) {
    std::printf("%s  %s\n", condition ? "ok   " : "ECHEC", name);
    std::fflush(stdout);
    if (!condition) {
        ++failures;
    }
}

[[noreturn]] void Abandon(const char* reason) {
    std::printf("ECHEC  %s (erreur %lu)\n", reason, GetLastError());
    std::fflush(stdout);
    ExitProcess(2);
}

HDESK desktop = nullptr;

// À appeler par chaque fil avant sa première fenêtre.
void JoinDesktop() {
    if (!SetThreadDesktop(desktop)) {
        Abandon("bureau d'essai inaccessible");
    }
}

// --- Fausse barre de Windows, sur son propre fil ---

std::atomic<HWND> nativeBar{nullptr};
// Appelé une fois, pendant que l'hôte attend la réponse de la barre de Windows.
std::function<void()> duringForward;

LRESULT CALLBACK NativeProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_COPYDATA) {
        if (duringForward) {
            const auto action = std::exchange(duringForward, nullptr);
            action();
        }
        return TRUE;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void StartNativeBar() {
    std::thread([] {
        JoinDesktop();
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = NativeProc;
        windowClass.lpszClassName = L"Shell_TrayWnd";
        // Autre module : l'hôte enregistre une classe du même nom.
        windowClass.hInstance = GetModuleHandleW(L"kernel32.dll");
        RegisterClassExW(&windowClass);
        nativeBar = CreateWindowExW(0, windowClass.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10,
                                    nullptr, nullptr, windowClass.hInstance, nullptr);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            DispatchMessageW(&message);
        }
    }).detach();
    for (int i = 0; i < 500 && !nativeBar; ++i) {
        Sleep(10);
    }
    if (!nativeBar) {
        Abandon("fausse barre de Windows");
    }
}

HWND FindHost() {
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr)) != nullptr) {
        if (window != nativeBar) {
            return window;
        }
    }
    return nullptr;
}

// --- Messages d'une application ---

struct IconMessage {
    TrayOperation operation = TrayOperation::Add;
    HWND window = nullptr;
    std::uint32_t id = 1;
    std::uint32_t callback = WM_APP + 1;
    HICON icon = nullptr;
};

LRESULT Send(HWND host, const IconMessage& icon) {
    std::vector<std::byte> bytes(1484, std::byte{0});
    const auto write32 = [&bytes](std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    };
    const auto handle = [](const void* value) {
        return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(value));
    };
    write32(0, kTraySignature);
    write32(4, static_cast<std::uint32_t>(icon.operation));
    write32(8 + 4, handle(icon.window));
    write32(8 + 8, icon.id);
    write32(8 + 12, kTrayHasMessage | (icon.icon ? kTrayHasIcon : 0u));
    write32(8 + 16, icon.callback);
    write32(8 + 20, handle(icon.icon));
    COPYDATASTRUCT data{1, static_cast<DWORD>(bytes.size()), bytes.data()};
    return SendMessageW(host, WM_COPYDATA, reinterpret_cast<WPARAM>(icon.window),
                        reinterpret_cast<LPARAM>(&data));
}

HWND CreateHidden(const wchar_t* className) {
    const HWND window = CreateWindowExW(0, className, L"", WS_POPUP, 0, 0, 1, 1, nullptr,
                                        nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) {
        Abandon("fenêtre d'essai");
    }
    return window;
}

// Exécute `application` sur un autre fil, comme un autre programme, pendant que
// celui-ci traite ses messages.
void RunApplication(const std::function<void(HWND)>& application) {
    const DWORD bar = GetCurrentThreadId();
    std::thread thread([&] {
        JoinDesktop();
        const HWND window = CreateHidden(L"Static");
        application(window);
        DestroyWindow(window);
        PostThreadMessageW(bar, WM_QUIT, 0, 0);
    });
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        DispatchMessageW(&message);
    }
    thread.join();
}

// --- Fausse fenêtre 7taskbar ---

constexpr UINT kExplorerRestarted = WM_APP + 1;
std::function<void()> onExplorerRestarted;

LRESULT CALLBACK BarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == kExplorerRestarted && onExplorerRestarted) {
        onExplorerRestarted();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

struct Bar {
    std::shared_ptr<TrayHost> host = std::make_shared<TrayHost>();
    HWND window = nullptr;
    int changes = 0;

    Bar() {
        if (!host->Start(GetModuleHandleW(nullptr), {0, 0, 100, 40}, [this] { ++changes; })) {
            Abandon("démarrage de l'hôte");
        }
        window = FindHost();
        if (!window) {
            Abandon("fenêtre de l'hôte");
        }
    }
};

// L'Explorateur redémarre pendant que l'hôte attend sa réponse : 7taskbar arrête
// l'hôte au milieu du traitement d'un message. L'objet doit survivre jusqu'au retour.
void StopDuringForwardTest(HWND barWindow) {
    Bar bar;
    const std::weak_ptr<TrayHost> watched = bar.host;
    bool stopped = false;
    bool aliveAfterStop = false;
    onExplorerRestarted = [&] {
        const std::shared_ptr<TrayHost> host = std::exchange(bar.host, nullptr);
        host->Stop();
        stopped = true;
    };
    duringForward = [&] {
        // Message « envoyé » : reçu pendant l'attente, contrairement à un message posté.
        SendNotifyMessageW(barWindow, kExplorerRestarted, 0, 0);
        for (int i = 0; i < 300 && !stopped; ++i) {
            Sleep(10);
        }
        Sleep(20);  // `host` ci-dessus est détruit : seul le traitement en cours le tient
        aliveAfterStop = !watched.expired();
    };
    LRESULT answer = 0;
    RunApplication([&](HWND window) {
        answer = Send(bar.window, {TrayOperation::Add, window, 1, WM_APP + 1, nullptr});
    });
    onExplorerRestarted = nullptr;
    Check(stopped, "arret recu pendant la retransmission");
    Check(aliveAfterStop, "hote garde en vie jusqu'a la fin du message");
    Check(watched.expired(), "hote detruit ensuite");
    Check(bar.changes == 0, "plus d'appel apres l'arret");
    Check(answer == TRUE, "l'application recoit sa reponse");
    Check(!IsWindow(bar.window), "fenetre fermee");
}

void AddAndRemoveTest() {
    Bar bar;
    RunApplication([&](HWND window) {
        const HICON icon = LoadIconW(nullptr, IDI_APPLICATION);
        Send(bar.window, {TrayOperation::Add, window, 1, WM_APP + 1, icon});
        Send(bar.window, {TrayOperation::Add, window, 2, WM_APP + 1, icon});
        Send(bar.window, {TrayOperation::Delete, window, 1, WM_APP + 1, nullptr});
    });
    const std::vector<TrayHost::Icon> icons = bar.host->VisibleIcons();
    Check(icons.size() == 1 && icons[0].id == 2 && icons[0].image, "ajout et retrait");
    Check(bar.changes == 3, "un appel par changement");
    Check(bar.host->Prune() && bar.host->VisibleIcons().empty(), "application fermee");
}

}  // namespace

int main() {
    desktop = CreateDesktopW(L"7taskbar-essais", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop) {
        Abandon("création du bureau d'essai");
    }
    JoinDesktop();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        Abandon("COM");
    }
    StartNativeBar();
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = BarProc;
    windowClass.lpszClassName = L"7taskbar.Essais";
    windowClass.hInstance = GetModuleHandleW(nullptr);
    RegisterClassExW(&windowClass);
    const HWND barWindow = CreateHidden(windowClass.lpszClassName);

    AddAndRemoveTest();
    StopDuringForwardTest(barWindow);

    std::printf("%s\n", failures == 0 ? "tout est bon" : "des essais ont echoue");
    std::fflush(stdout);
    // Le fil de la fausse barre tourne encore : sortie sans l'attendre.
    ExitProcess(failures == 0 ? 0u : 1u);
}
