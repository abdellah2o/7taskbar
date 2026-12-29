// Essais de l'hôte de la zone de notification avec de vraies fenêtres et de vrais
// messages. Tout se passe sur un bureau Windows séparé et invisible : la barre des
// tâches de la session et 7taskbar, s'il tourne, ne voient rien.

#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "core/tray_protocol.h"
#include "core/tray_snapshot.h"
#include "tray/tray_host.h"
#include "tray/tray_store.h"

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

// Ce que Windows sait des icônes, désignées par leur identifiant ou, pour une icône
// à GUID, par son premier octet.
struct NativeKnowledge {
    std::uint32_t id = 0;
    std::uint8_t guid = 0;
    bool hidden = false;
};
std::mutex nativeMutex;
std::vector<NativeKnowledge> nativeIcons;

void SetNativeIcons(std::vector<NativeKnowledge> icons) {
    const std::lock_guard lock(nativeMutex);
    nativeIcons = std::move(icons);
}

// Réponse à Shell_NotifyIconGetRect. shell32 (relevé sur Windows 11 build 26300)
// demande la taille (2), puis la position (1), en 40 octets : signature, question,
// taille, 0, fenêtre, identifiant, GUID. L'Explorateur répond 0 pour une icône
// inconnue, 0xFFFFFFFF pour une icône masquée par son application.
LRESULT AnswerPlace(const COPYDATASTRUCT& data) {
    std::uint32_t fields[10] = {};
    if (data.cbData != sizeof(fields)) {
        return 0;
    }
    std::memcpy(fields, data.lpData, sizeof(fields));
    const auto guid = static_cast<std::uint8_t>(fields[6] & 0xFFu);
    const std::lock_guard lock(nativeMutex);
    for (const NativeKnowledge& icon : nativeIcons) {
        if (guid != 0 ? icon.guid == guid : icon.guid == 0 && icon.id == fields[5]) {
            return icon.hidden       ? LRESULT{0xFFFFFFFFu}
                   : fields[1] == 2 ? LRESULT{MAKELONG(32, 48)}
                                    : LRESULT{MAKELONG(1598, 1040)};
        }
    }
    return 0;
}

LRESULT CALLBACK NativeProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_COPYDATA) {
        if (const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
            data->dwData == 3) {
            return AnswerPlace(*data);
        }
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
    const wchar_t* tip = nullptr;
    bool hidden = false;
    std::uint8_t guid = 0;  // premier octet du GUID, 0 : sans GUID
    std::uint32_t version = 0;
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
    write32(8 + 12, kTrayHasMessage | (icon.icon ? kTrayHasIcon : 0u) |
                        (icon.tip ? kTrayHasTip : 0u) | (icon.hidden ? kTrayHasState : 0u) |
                        (icon.guid ? kTrayHasGuid : 0u));
    write32(8 + 16, icon.callback);
    write32(8 + 20, handle(icon.icon));
    for (std::size_t i = 0; icon.tip && icon.tip[i] != L'\0' && i < 127; ++i) {
        std::memcpy(bytes.data() + 8 + 24 + i * 2, &icon.tip[i], 2);
    }
    write32(8 + 280, icon.hidden ? kTrayStateHidden : 0u);
    write32(8 + 284, icon.hidden ? kTrayStateHidden : 0u);
    write32(8 + 800, icon.version);
    bytes[8 + 936] = std::byte{icon.guid};
    COPYDATASTRUCT data{1, static_cast<DWORD>(bytes.size()), bytes.data()};
    return SendMessageW(host, WM_COPYDATA, reinterpret_cast<WPARAM>(icon.window),
                        reinterpret_cast<LPARAM>(&data));
}

// Messages reçus par la fenêtre de la fausse application.
std::vector<UINT> received;

LRESULT CALLBACK ApplicationProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_CLOSE || message >= WM_USER) {
        received.push_back(message);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void RegisterWindowClass(const wchar_t* name, WNDPROC procedure) {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = procedure;
    windowClass.lpszClassName = name;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    RegisterClassExW(&windowClass);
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
        const HWND window = CreateHidden(L"7taskbar.Application");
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

// Exécute la fonction pointée par lParam sur le fil de la barre.
constexpr UINT kRunOnBar = WM_APP + 1;

LRESULT CALLBACK BarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == kRunOnBar) {
        (*reinterpret_cast<const std::function<void()>*>(lParam))();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

struct Bar {
    std::shared_ptr<TrayHost> host = std::make_shared<TrayHost>();
    HWND window = nullptr;
    int changes = 0;

    explicit Bar(std::vector<SavedTrayIcon> saved = {}) {
        if (!host->Start(GetModuleHandleW(nullptr), {0, 0, 100, 40}, [this] { ++changes; },
                         std::move(saved))) {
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
    const std::function<void()> explorerRestarted = [&] {
        const std::shared_ptr<TrayHost> host = std::exchange(bar.host, nullptr);
        host->Stop();
        stopped = true;
    };
    duringForward = [&] {
        // Message « envoyé » : reçu pendant l'attente, contrairement à un message posté.
        SendNotifyMessageW(barWindow, kRunOnBar, 0,
                           reinterpret_cast<LPARAM>(&explorerRestarted));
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

// Comme la barre de Windows, l'hôte refuse les messages des programmes bridés.
void FilterTest() {
    Bar bar;
    CHANGEFILTERSTRUCT status{};
    status.cbSize = sizeof(status);
    // Demander l'autorisation dit si elle était déjà donnée.
    const bool asked =
        ChangeWindowMessageFilterEx(bar.window, WM_COPYDATA, MSGFLT_ALLOW, &status) != FALSE;
    Check(asked && status.ExtStatus == MSGFLTINFO_NONE, "programmes brides refuses");
}

HICON SquareIcon(int side) {
    const std::vector<std::uint8_t> pixels(static_cast<std::size_t>(side) * side * 4, 0xFF);
    const std::vector<std::uint8_t> mask(static_cast<std::size_t>(side) * side / 8, 0);
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = CreateBitmap(side, side, 1, 32, pixels.data());
    info.hbmMask = CreateBitmap(side, side, 1, 1, mask.data());
    const HICON icon = CreateIconIndirect(&info);
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    if (!icon) {
        Abandon("icône d'essai");
    }
    return icon;
}

void ImageSizeTest() {
    Bar bar;
    RunApplication([&](HWND window) {
        const HICON large = SquareIcon(512);
        const HICON normal = SquareIcon(32);
        Send(bar.window, {TrayOperation::Add, window, 1, WM_APP + 1, large});
        Send(bar.window, {TrayOperation::Add, window, 2, WM_APP + 1, normal});
        DestroyIcon(large);
        DestroyIcon(normal);
    });
    const std::vector<TrayHost::Icon> icons = bar.host->VisibleIcons();
    Check(icons.size() == 2 && icons[0].image->width == 80 && icons[0].image->height == 80 &&
              icons[0].image->pixels.size() == 80u * 80u,
          "grande image reduite");
    Check(icons.size() == 2 && icons[1].image->width == 32 && icons[1].image->height == 32,
          "image normale gardee telle quelle");
}

void ClickTest(HWND barWindow) {
    Bar bar;
    received.clear();
    RunApplication([&](HWND window) {
        const HICON icon = LoadIconW(nullptr, IDI_APPLICATION);
        Send(bar.window, {TrayOperation::Add, window, 1, WM_APP + 7, icon});
        Send(bar.window, {TrayOperation::Add, window, 2, WM_CLOSE, icon});
        const std::function<void()> click = [&] {
            for (const TrayHost::Icon& shown : bar.host->VisibleIcons()) {
                bar.host->SendMouse(shown.key, WM_LBUTTONUP, {5, 5});
            }
        };
        SendMessageW(barWindow, kRunOnBar, 0, reinterpret_cast<LPARAM>(&click));
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
    });
    Check(received == std::vector<UINT>{WM_APP + 7}, "clic transmis, message de Windows refuse");
}

const SavedTrayIcon* FindSaved(const std::vector<SavedTrayIcon>& icons, std::uint32_t id) {
    const auto found = std::find_if(icons.begin(), icons.end(), [id](const SavedTrayIcon& i) {
        return i.entry.id == id;
    });
    return found != icons.end() ? &*found : nullptr;
}

// Notre fausse barre répond comme l'Explorateur de Windows 11 (build 26300), mais
// c'est le shell32 de la machine qui traduit : S_FALSE sur cette build pour une icône
// masquée, une erreur sur Windows Server 2022, comme pour une icône inconnue.
bool WindowsTellsHiddenIcons(HWND window) {
    SetNativeIcons({{1, 0, true}});
    NOTIFYICONIDENTIFIER identifier{};
    identifier.cbSize = sizeof(identifier);
    identifier.hWnd = window;
    identifier.uID = 1;
    RECT place{};
    const HRESULT answer = Shell_NotifyIconGetRect(&identifier, &place);
    SetNativeIcons({});
    std::printf("       shell32 repond 0x%08lX pour une icone masquee\n",
                static_cast<unsigned long>(answer));
    return answer == S_FALSE;
}

// 7taskbar est fermé puis relancé pendant que les applications continuent, sans
// redéposer leurs icônes.
void RestartTest(HWND barWindow) {
    std::vector<SavedTrayIcon> saved;
    std::vector<SavedTrayIcon> before;
    std::vector<SavedTrayIcon> after;
    std::vector<TrayHost::Icon> shown;
    std::uint64_t restoredKey = 0;
    std::size_t afterAdd = 0;
    std::uint64_t keyAfterAdd = 0;
    std::wstring tipAfterAdd;
    std::size_t afterDelete = 0;
    const bool tellsHidden = WindowsTellsHiddenIcons(barWindow);
    received.clear();
    std::optional<Bar> bar;
    bar.emplace();
    RunApplication([&](HWND window) {
        const auto onBar = [barWindow](const std::function<void()>& action) {
            SendMessageW(barWindow, kRunOnBar, 0, reinterpret_cast<LPARAM>(&action));
        };
        const HICON icon = SquareIcon(32);
        const HWND closed = CreateHidden(L"7taskbar.Application");
        const HWND first = bar->window;
        Send(first, {TrayOperation::Add, window, 1, WM_APP + 7, icon, L"Avant"});
        Send(first, {TrayOperation::SetVersion, window, 1, 0, nullptr, nullptr, false, 0, 3});
        Send(first, {TrayOperation::Add, window, 2, WM_APP + 1, icon, L"Masquée", true});
        Send(first, {TrayOperation::Add, window, 3, WM_APP + 1, icon, L"Retirée ensuite"});
        Send(first, {TrayOperation::Add, window, 4, WM_APP + 1, icon, L"Masquée ensuite"});
        Send(first, {TrayOperation::Add, window, 5, WM_APP + 1, icon, L"GUID", false, 9});
        Send(first, {TrayOperation::Add, window, 6, WM_APP + 1, icon, L"Autre processus"});
        Send(first, {TrayOperation::Add, window, 7, WM_APP + 1, icon, L"Processus relancé"});
        Send(first, {TrayOperation::Add, closed, 8, WM_APP + 1, icon, L"Fenêtre fermée"});
        DestroyIcon(icon);
        onBar([&] {
            before = bar->host->Snapshot();
            bar.reset();  // fermeture de 7taskbar
        });
        DestroyWindow(closed);
        SetNativeIcons({{1}, {2, 0, true}, {4, 0, true}, {0, 9}, {6}, {7}, {8}});
        onBar([&] {
            // Par le même chemin que le vrai fichier.
            if (auto parsed = ParseTrayIcons(SerializeTrayIcons(before))) {
                saved = std::move(*parsed);
            }
            for (SavedTrayIcon& i : saved) {
                i.process += i.entry.id == 6 ? 4 : 0;
                i.processStarted -= i.entry.id == 7 ? 1 : 0;
            }
            bar.emplace(saved);  // relance
            after = bar->host->Snapshot();
            shown = bar->host->VisibleIcons();
            if (!shown.empty()) {
                restoredKey = shown[0].key;
                bar->host->SendMouse(restoredKey, WM_LBUTTONUP, {5, 5});
            }
        });
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        // Une application qui, elle, redépose son icône.
        const HWND second = bar->window;
        Send(second, {TrayOperation::Add, window, 1, WM_APP + 7, nullptr, L"Après"});
        onBar([&] {
            afterAdd = bar->host->count();
            const auto icons = bar->host->VisibleIcons();
            keyAfterAdd = icons.empty() ? 0 : icons[0].key;
            tipAfterAdd = icons.empty() ? L"" : icons[0].tip;
        });
        Send(second, {TrayOperation::Delete, window, 1, 0, nullptr});
        onBar([&] { afterDelete = bar->host->count(); });
    });
    SetNativeIcons({});

    Check(before.size() == 8 && saved.size() == 8, "toutes les icones enregistrees");
    const SavedTrayIcon* plain = FindSaved(after, 1);
    const SavedTrayIcon* original = FindSaved(before, 1);
    Check(plain && original && plain->entry.tip == L"Avant" && plain->entry.version == 3 &&
              plain->entry.callback == WM_APP + 7 && !plain->entry.hidden &&
              plain->width == 32 && plain->height == 32 && plain->pixels == original->pixels &&
              plain->process == GetCurrentProcessId() && plain->processStarted != 0,
          "icone reprise a l'identique");
    // Sans réponse sûre de Windows, une icône masquée est écartée comme une inconnue.
    const auto hiddenAsExpected = [&](std::uint32_t id) {
        const SavedTrayIcon* icon = FindSaved(after, id);
        return tellsHidden ? icon && icon->entry.hidden : !icon;
    };
    Check(hiddenAsExpected(2), tellsHidden ? "icone masquee reprise"
                                           : "icone masquee ecartee (reponse ambigue)");
    Check(!FindSaved(after, 3), "icone retiree entre-temps ecartee");
    Check(hiddenAsExpected(4), tellsHidden ? "icone masquee entre-temps : etat de Windows"
                                           : "icone masquee entre-temps ecartee (idem)");
    Check(FindSaved(after, 5) && FindSaved(after, 5)->entry.hasGuid, "icone a GUID reprise");
    Check(!FindSaved(after, 6), "autre processus ecarte");
    Check(!FindSaved(after, 7), "processus relance sous le meme numero ecarte");
    Check(!FindSaved(after, 8), "fenetre fermee ecartee");
    const std::size_t kept = tellsHidden ? 4 : 2;
    Check(after.size() == kept && shown.size() == 2, "seules les icones montrees sont affichees");
    // En version 3, le clic est suivi de NIN_SELECT, par le même message.
    Check(received == std::vector<UINT>{WM_APP + 7, WM_APP + 7}, "clic sur une icone reprise");
    Check(afterAdd == kept && keyAfterAdd == restoredKey && tipAfterAdd == L"Après",
          "icone redeposee : mise a jour, pas de doublon");
    Check(afterDelete == kept - 1, "icone reprise puis retiree");
}

// L'enregistrement est refait quand une icône arrive, part ou reçoit une image, pas
// à chaque image d'une icône animée.
void RevisionTest() {
    Bar bar;
    std::vector<std::uint64_t> revisions;
    RunApplication([&](HWND window) {
        const HICON icon = SquareIcon(16);
        const auto step = [&](const IconMessage& message) {
            Send(bar.window, message);
            revisions.push_back(bar.host->revision());
        };
        step({TrayOperation::Add, window, 1});
        step({TrayOperation::Modify, window, 1, WM_APP + 1, icon});
        step({TrayOperation::Modify, window, 1, WM_APP + 1, icon, L"Nouvelle infobulle"});
        step({TrayOperation::Delete, window, 1});
        DestroyIcon(icon);
    });
    Check(revisions.size() == 4 && revisions[0] != revisions[1] &&
              revisions[1] == revisions[2] && revisions[2] != revisions[3],
          "changements qui meritent un enregistrement");
}

// Le vrai fichier, dans un dossier temporaire.
void StoreTest() {
    wchar_t temporary[MAX_PATH + 1] = {};
    GetTempPathW(static_cast<DWORD>(std::size(temporary)), temporary);
    const std::filesystem::path directory =
        std::filesystem::path(temporary) /
        (L"7taskbar-essais-" + std::to_wstring(GetCurrentProcessId()));
    SetEnvironmentVariableW(L"SEVENTASKBAR_CONFIG_DIR", directory.c_str());
    const std::filesystem::path file = directory / L"icones.bin";
    Check(LoadTrayIcons().empty(), "sans fichier : rien a reprendre");

    SavedTrayIcon icon;
    icon.entry.window = 0x1234;
    icon.entry.tip = L"Été";
    icon.process = 42;
    Check(SaveTrayIcons({icon}), "fichier ecrit, dossier cree");
    const std::vector<SavedTrayIcon> loaded = LoadTrayIcons();
    Check(loaded.size() == 1 && loaded[0].entry.tip == L"Été", "fichier relu");
    Check(SaveTrayIcons({}) && LoadTrayIcons().empty(), "fichier remplace");

    std::ofstream(file, std::ios::binary) << "n'importe quoi";
    Check(LoadTrayIcons().empty(), "fichier abime ignore");
    std::error_code error;
    std::filesystem::resize_file(file, kMaxTraySnapshotBytes + 1, error);
    Check(!error && LoadTrayIcons().empty(), "fichier trop gros ignore");

    std::filesystem::remove(file, error);
    std::filesystem::remove(directory, error);
    Check(!std::filesystem::exists(directory), "dossier d'essai retire");
    SetEnvironmentVariableW(L"SEVENTASKBAR_CONFIG_DIR", nullptr);
}

}  // namespace

int main() {
    // Un bureau par lancement : deux essais simultanés (Release et Debug) verraient
    // sinon les fenêtres l'un de l'autre.
    const std::wstring name = L"7taskbar-essais-" + std::to_wstring(GetCurrentProcessId());
    desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop) {
        Abandon("création du bureau d'essai");
    }
    JoinDesktop();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        Abandon("COM");
    }
    StartNativeBar();
    RegisterWindowClass(L"7taskbar.Application", ApplicationProc);
    RegisterWindowClass(L"7taskbar.Essais", BarProc);
    const HWND barWindow = CreateHidden(L"7taskbar.Essais");

    AddAndRemoveTest();
    StopDuringForwardTest(barWindow);
    FilterTest();
    ImageSizeTest();
    ClickTest(barWindow);
    RestartTest(barWindow);
    RevisionTest();
    StoreTest();

    std::printf("%s\n", failures == 0 ? "tout est bon" : "des essais ont echoue");
    std::fflush(stdout);
    // Le fil de la fausse barre tourne encore : sortie sans l'attendre.
    ExitProcess(failures == 0 ? 0u : 1u);
}
