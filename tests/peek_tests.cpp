// Essais de l'aperçu avec de vraies fenêtres : à qui irait un clic, pendant et après
// l'aperçu. Tout se passe sur un bureau Windows séparé et invisible, sans souris.

#include <windows.h>

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "app_ids.h"
#include "ui/peek_window.h"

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

// Fenêtre « d'une autre application » : sur son propre fil, car Windows ne laisse un
// clic traverser une fenêtre ordinaire que vers une fenêtre du même fil.
HWND StartApplication(const RECT& area) {
    static HWND window = nullptr;
    const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread([area, ready] {
        if (!SetThreadDesktop(desktop)) {
            Abandon("bureau d'essai inaccessible");
        }
        window = CreateWindowExW(0, L"Static", L"Application", WS_POPUP | WS_VISIBLE | SS_NOTIFY,
                                 area.left, area.top, area.right - area.left,
                                 area.bottom - area.top, nullptr, nullptr, nullptr, nullptr);
        SetEvent(ready);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            DispatchMessageW(&message);
        }
    }).detach();
    WaitForSingleObject(ready, 5000);
    if (!window) {
        Abandon("fenêtre d'essai");
    }
    return window;
}

void Pump(DWORD milliseconds) {
    const ULONGLONG end = GetTickCount64() + milliseconds;
    for (ULONGLONG now = GetTickCount64(); now < end; now = GetTickCount64()) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>(end - now), QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
    }
}

// Les deux fenêtres de l'aperçu.
std::vector<HWND> Layers() {
    std::vector<HWND> layers;
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kPeekWindowClass, nullptr)) != nullptr;) {
        layers.push_back(w);
    }
    return layers;
}

bool Shown() {
    for (const HWND layer : Layers()) {
        if (IsWindowVisible(layer)) {
            return true;
        }
    }
    return false;
}

// L'aperçu dure environ 200 ms à la disparition : chaque état est contrôlé tout de
// suite, puis au milieu du fondu.
void ClickThroughTest() {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const POINT point{(monitor.rcWork.left + monitor.rcWork.right) / 2,
                      (monitor.rcWork.top + monitor.rcWork.bottom) / 2};
    const HWND application = StartApplication(
        {point.x - 200, point.y - 150, point.x + 200, point.y + 150});
    const HWND bar = CreateWindowExW(WS_EX_TOPMOST, L"Static", L"Barre", WS_POPUP | WS_VISIBLE,
                                     monitor.rcWork.left, monitor.rcWork.bottom - 40, 200, 40,
                                     nullptr, nullptr, nullptr, nullptr);
    PeekWindow peek;
    if (!peek.Create(GetModuleHandleW(nullptr))) {
        Abandon("création de l'aperçu");
    }
    const std::vector<HWND> layers = Layers();
    Check(layers.size() == 2, "deux fenetres d'apercu");
    const auto hit = [&point] { return WindowFromPoint(point); };
    const auto onPeek = [&] { return hit() == layers[0] || hit() == layers[1]; };

    Check(hit() == application, "sans apercu, le clic va a l'application");
    peek.Show(nullptr, {application}, bar);
    Check(Shown() && onPeek(), "apercu affiche : il recoit le clic");
    Pump(300);
    Check(Shown() && onPeek(), "apercu en place : il recoit le clic");

    peek.Hide();
    Check(Shown() && hit() == application, "debut de la disparition : le clic traverse");
    Pump(80);
    Check(Shown() && hit() == application, "milieu de la disparition : le clic traverse");

    peek.Show(nullptr, {application}, bar);
    Check(Shown() && onPeek(), "apercu revenu pendant le fondu : il recoit de nouveau le clic");
    Pump(300);
    Check(Shown() && onPeek(), "apercu revenu en place");

    peek.Hide();
    Pump(500);
    Check(!Shown() && hit() == application, "apercu disparu");
    peek.Show(nullptr, {application}, bar);
    Check(Shown() && onPeek(), "nouvel apercu : il recoit le clic");
    peek.Show(IsWindow(application) ? application : nullptr, {application}, bar);
    Check(Shown() && onPeek(), "changement de cible : il recoit toujours le clic");
    peek.Hide();
    Check(hit() == application, "nouvelle disparition : le clic traverse");
    Pump(500);
    Check(!Shown(), "apercu disparu de nouveau");
    DestroyWindow(bar);
}

}  // namespace

int main() {
    const std::wstring name = L"7taskbar-apercu-" + std::to_wstring(GetCurrentProcessId());
    desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) {
        Abandon("création du bureau d'essai");
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        Abandon("COM");
    }
    ClickThroughTest();
    std::printf("%s\n", failures == 0 ? "tout est bon" : "des essais ont echoue");
    std::fflush(stdout);
    // Le fil de l'application d'essai tourne encore : sortie sans l'attendre.
    ExitProcess(failures == 0 ? 0u : 1u);
}
