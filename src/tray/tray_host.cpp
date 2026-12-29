#include "tray/tray_host.h"

#include <shellapi.h>
#include <windowsx.h>

#include <cstring>
#include <span>
#include <utility>

#include "appbar/native_taskbar.h"
#include "core/appbar_protocol.h"
#include "win/handles.h"

namespace seventaskbar {
namespace {

constexpr wchar_t kTrayClass[] = L"Shell_TrayWnd";
constexpr wchar_t kNotifyClass[] = L"TrayNotifyWnd";

// Une des barres des tâches de Windows (écran principal ou secondaire).
bool IsNativeTaskbar(HWND window) noexcept {
    wchar_t name[32] = {};
    return window && GetClassNameW(window, name, static_cast<int>(std::size(name))) > 0 &&
           (wcscmp(name, kTrayClass) == 0 || wcscmp(name, L"Shell_SecondaryTrayWnd") == 0);
}

constexpr ULONG_PTR kCopyDataAppBar = 0;
constexpr ULONG_PTR kCopyDataNotifyIcon = 1;
constexpr UINT kForwardTimeoutMs = 3000;
// Une question à Windows prend moins d'une milliseconde. S'il ne répond plus, on
// renonce aux icônes restantes plutôt que de retarder la barre.
constexpr ULONGLONG kRestoreBudgetMs = 2000;

// Les handles du protocole sont sur 32 bits, étendus avec leur signe.
HANDLE FromWire(std::uint32_t value) noexcept {
    return reinterpret_cast<HANDLE>(
        static_cast<LONG_PTR>(static_cast<std::int32_t>(value)));
}

enum class NativeIcon { Unknown, Shown, Hidden };

// Ce que la barre de Windows sait d'une icône. Relevé sur Windows 11 build 26300 :
// S_OK si elle est affichée (même derrière la flèche), S_FALSE si son application
// la masque, une erreur si elle a été retirée ou n'a jamais existé.
NativeIcon AskNative(const TrayEntry& entry) noexcept {
    NOTIFYICONIDENTIFIER identifier{};
    identifier.cbSize = sizeof(identifier);
    if (entry.hasGuid) {
        static_assert(sizeof(identifier.guidItem) == sizeof(entry.guid));
        std::memcpy(&identifier.guidItem, entry.guid.data(), entry.guid.size());
    } else {
        identifier.hWnd = static_cast<HWND>(FromWire(entry.window));
        identifier.uID = entry.id;
    }
    RECT place{};
    const HRESULT answer = Shell_NotifyIconGetRect(&identifier, &place);
    return answer == S_OK      ? NativeIcon::Shown
           : answer == S_FALSE ? NativeIcon::Hidden
                               : NativeIcon::Unknown;
}

}  // namespace

std::vector<TrayHost::Kept> TrayHost::StillPresent(std::vector<SavedTrayIcon> saved) {
    std::vector<Kept> kept;
    const ULONGLONG start = GetTickCount64();
    for (SavedTrayIcon& icon : saved) {
        // Même fenêtre et même processus : Windows réutilise les deux numéros, pas
        // l'heure de création. Celle d'un service de Windows est illisible, et doit
        // alors l'être encore.
        Owner owner = OwnerOf(icon.entry.window);
        if (owner.process == 0 || owner.process != icon.process ||
            owner.started != icon.processStarted) {
            continue;
        }
        // Une application peut avoir retiré, montré ou masqué son icône pendant
        // que 7taskbar ne tournait pas : Windows, lui, l'a su.
        const NativeIcon native = AskNative(icon.entry);
        if (native != NativeIcon::Unknown) {
            icon.entry.hidden = native == NativeIcon::Hidden;
            kept.push_back({std::move(icon), std::move(owner)});
        }
        if (GetTickCount64() - start > kRestoreBudgetMs) {
            break;
        }
    }
    return kept;
}

bool TrayHost::Start(HINSTANCE instance, const Rect& barRect, std::function<void()> onChange,
                     std::vector<SavedTrayIcon> saved) noexcept {
    Stop();
    if (!native_taskbar::FindNative()) {
        return false;  // sans vraie barre à qui retransmettre, on s'abstient
    }
    try {
        // Avant de créer notre fenêtre : les questions vont droit à Windows, et
        // aucune application ne peut encore nous envoyer d'icône.
        for (Kept& kept : StillPresent(std::move(saved))) {
            if (const std::uint64_t key = list_.Restore(std::move(kept.icon.entry))) {
                owners_[key] = std::move(kept.owner);
                if (IconPtr image = IconFromPixels(kept.icon.width, kept.icon.height,
                                                   std::move(kept.icon.pixels))) {
                    images_[key] = std::move(image);
                }
            }
        }
        onChange_ = std::move(onChange);
    } catch (...) {
        Stop();
        return false;
    }
    instance_ = instance;
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &TrayHost::WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kTrayClass;
    RegisterClassExW(&windowClass);
    WNDCLASSEXW childClass = windowClass;
    childClass.lpfnWndProc = DefWindowProcW;
    childClass.lpszClassName = kNotifyClass;
    RegisterClassExW(&childClass);

    // La fenêtre est créée sans état, puis marquée comme nôtre avant d'être mise
    // au premier plan : le masquage de la barre native doit toujours l'ignorer.
    const HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW, kTrayClass, L"", WS_POPUP, barRect.left, barRect.top,
        barRect.right - barRect.left, barRect.bottom - barRect.top, nullptr, nullptr,
        instance, nullptr);
    if (!window) {
        Stop();
        return false;
    }
    if (!SetPropW(window, native_taskbar::kOwnWindowProperty, reinterpret_cast<HANDLE>(1))) {
        DestroyWindow(window);
        Stop();
        return false;
    }
    window_ = window;
    SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    notifyChild_ = CreateWindowExW(0, kNotifyClass, L"", WS_CHILD, 0, 0, 0, 0, window_,
                                   nullptr, instance, nullptr);
    // Pas de ChangeWindowMessageFilterEx ici : comme la barre de Windows, cette
    // fenêtre doit refuser les messages des programmes bridés (bacs à sable). Nous
    // les transmettrions sinon à l'Explorateur avec nos propres droits. Les
    // applications élevées, elles, n'ont besoin d'aucune autorisation.
    Place(barRect);
    return true;
}

void TrayHost::Stop() noexcept {
    if (window_) {
        // Plus aucun message pour cet objet, qui peut être en cours de destruction.
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        RemovePropW(window_, native_taskbar::kOwnWindowProperty);
        DestroyWindow(window_);
        window_ = nullptr;
        notifyChild_ = nullptr;
        UnregisterClassW(kTrayClass, instance_);
        UnregisterClassW(kNotifyClass, instance_);
    }
    onChange_ = nullptr;
    list_.Clear();
    images_.clear();
    owners_.clear();
}

void TrayHost::AskForIcons() noexcept {
    PostMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}

void TrayHost::Place(const Rect& barRect) noexcept {
    if (window_) {
        SetWindowPos(window_, HWND_TOPMOST, barRect.left, barRect.top,
                     barRect.right - barRect.left, barRect.bottom - barRect.top,
                     SWP_NOACTIVATE);
    }
}

bool TrayHost::Prune() noexcept {
    const bool removed = list_.RemoveIf([](const TrayEntry& entry) {
        return !IsWindow(static_cast<HWND>(FromWire(entry.window)));
    });
    if (removed) {
        const auto gone = [this](const auto& item) {
            for (const TrayEntry& entry : list_.entries()) {
                if (entry.key == item.first) {
                    return false;
                }
            }
            return true;
        };
        std::erase_if(images_, gone);
        std::erase_if(owners_, gone);
    }
    return removed;
}

std::vector<TrayHost::Icon> TrayHost::VisibleIcons() const {
    std::vector<Icon> icons;
    for (const TrayEntry& entry : list_.entries()) {
        const auto image = images_.find(entry.key);
        if (!entry.hidden && image != images_.end()) {
            const auto owner = owners_.find(entry.key);
            icons.push_back({entry.key, entry.tip, image->second,
                             owner != owners_.end() ? owner->second.path : std::wstring(),
                             entry.id, entry.hasGuid, entry.guid});
        }
    }
    return icons;
}

std::vector<SavedTrayIcon> TrayHost::Snapshot() const {
    std::vector<SavedTrayIcon> icons;
    for (const TrayEntry& entry : list_.entries()) {
        const auto owner = owners_.find(entry.key);
        if (owner == owners_.end() || owner->second.process == 0) {
            continue;
        }
        SavedTrayIcon icon;
        icon.entry = entry;
        icon.process = owner->second.process;
        icon.processStarted = owner->second.started;
        if (const auto image = images_.find(entry.key); image != images_.end()) {
            icon.width = image->second->width;
            icon.height = image->second->height;
            icon.pixels = image->second->pixels;
        }
        icons.push_back(std::move(icon));
    }
    return icons;
}

TrayHost::Owner TrayHost::OwnerOf(std::uint32_t window) {
    Owner owner;
    owner.window = window;
    GetWindowThreadProcessId(static_cast<HWND>(FromWire(window)), &owner.process);
    const UniqueHandle process(
        owner.process ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, owner.process)
                      : nullptr);
    if (!process) {
        return owner;
    }
    wchar_t path[1024];
    DWORD length = static_cast<DWORD>(std::size(path));
    if (QueryFullProcessImageNameW(process.get(), 0, path, &length)) {
        owner.path.assign(path, length);
    }
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (GetProcessTimes(process.get(), &creation, &exit, &kernel, &user)) {
        owner.started = (static_cast<std::uint64_t>(creation.dwHighDateTime) << 32) |
                        creation.dwLowDateTime;
    }
    return owner;
}

LRESULT TrayHost::Forward(UINT message, WPARAM wParam, LPARAM lParam) const noexcept {
    const HWND native = native_taskbar::FindNative();
    DWORD_PTR result = 0;
    if (native && SendMessageTimeoutW(native, message, wParam, lParam,
                                      SMTO_ABORTIFHUNG | SMTO_NORMAL, kForwardTimeoutMs,
                                      &result)) {
        return static_cast<LRESULT>(result);
    }
    return 0;
}

LRESULT TrayHost::OnCopyData(WPARAM wParam, LPARAM lParam) noexcept {
    const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
    bool changed = false;
    bool accepted = false;
    if (data && data->dwData == kCopyDataNotifyIcon && data->lpData) {
        try {
            const std::optional<TrayMessage> message = ParseTrayMessage(
                {static_cast<const std::byte*>(data->lpData), data->cbData});
            if (message) {
                const TrayChange change = list_.Apply(*message);
                changed = change.changed;
                accepted = change.entry && message->operation == TrayOperation::Add;
                if (change.removed != 0) {
                    images_.erase(change.removed);
                    owners_.erase(change.removed);
                }
                if (change.entry) {
                    // Relevé à chaque dépôt : le numéro de fenêtre d'une application
                    // fermée a pu passer à une autre. Une icône identifiée par GUID
                    // peut aussi changer de fenêtre.
                    Owner& owner = owners_[change.entry->key];
                    if (message->operation == TrayOperation::Add ||
                        owner.window != change.entry->window) {
                        owner = OwnerOf(change.entry->window);
                    }
                }
                // L'application peut détruire son icône dès notre retour : elle
                // est copiée tout de suite.
                if (change.entry && (message->flags & kTrayHasIcon)) {
                    IconPtr image =
                        loader_.FromIcon(static_cast<HICON>(FromWire(message->icon)),
                                         kMaxTrayIconPixels);
                    if (image) {
                        IconPtr& current = images_[change.entry->key];
                        firstImages_ += current ? 0 : 1;
                        current = std::move(image);
                    }
                }
            }
        } catch (...) {
        }
    }
    // Dans tous les cas, y compris les messages d'AppBar, la vraie barre doit
    // recevoir exactement ce qui nous a été envoyé. Stop() peut être appelé pendant
    // cette attente : la liste est alors vide et `onChange_` aussi.
    LRESULT result = Forward(WM_COPYDATA, wParam, lParam);
    // Une icône déjà connue de Windows est refusée par lui : pour nous, l'ajout
    // a réussi.
    if (accepted) {
        result = TRUE;
    }
    if (data && data->dwData == kCopyDataAppBar && data->lpData) {
        const std::optional<AppBarRequest> request = ParseAppBarRequest(
            {static_cast<const std::byte*>(data->lpData), data->cbData});
        DWORD explorer = 0;
        GetWindowThreadProcessId(native_taskbar::FindNative(), &explorer);
        // L'Explorateur (et Open-Shell, qui y vit) garde la vraie réponse.
        if (request && request->process != explorer) {
            result = HideNativeAutoHide(request->message, result,
                                        IsNativeTaskbar(reinterpret_cast<HWND>(result)));
        }
    }
    if (changed && onChange_) {
        try {
            // Copie : Stop() pourrait aussi être appelé pendant cet appel.
            const std::function<void()> notify = onChange_;
            notify();
        } catch (...) {
        }
    }
    return result;
}

void TrayHost::SendMouse(std::uint64_t key, UINT message, POINT anchor) noexcept {
    for (const TrayEntry& entry : list_.entries()) {
        if (entry.key != key) {
            continue;
        }
        const HWND target = static_cast<HWND>(FromWire(entry.window));
        DWORD process = 0;
        GetWindowThreadProcessId(target, &process);
        // Windows réattribue les numéros des fenêtres fermées : le clic ne doit pas
        // partir chez une autre application que celle qui a déposé l'icône.
        const auto owner = owners_.find(key);
        if (!IsTrayCallback(entry.callback) || process == 0 || owner == owners_.end() ||
            owner->second.process != process) {
            return;
        }
        // Permet à l'application d'afficher son menu au premier plan.
        AllowSetForegroundWindow(process);
        const UINT callback = entry.callback;
        const UINT id = entry.id;
        const bool modern = entry.version >= NOTIFYICON_VERSION_4;
        const auto notify = [&](UINT event) {
            if (modern) {
                SendNotifyMessageW(target, callback, MAKEWPARAM(anchor.x, anchor.y),
                                   MAKELPARAM(event, id));
            } else {
                SendNotifyMessageW(target, callback, id, static_cast<LPARAM>(event));
            }
        };
        const bool extended = entry.version >= NOTIFYICON_VERSION;
        notify(message);
        if (extended && message == WM_LBUTTONUP) {
            notify(NIN_SELECT);
        }
        if (extended && message == WM_RBUTTONUP) {
            notify(WM_CONTEXTMENU);
        }
        return;
    }
}

LRESULT CALLBACK TrayHost::WindowProc(HWND window, UINT message, WPARAM wParam,
                                      LPARAM lParam) noexcept {
    auto* host = reinterpret_cast<TrayHost*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    // Gardé jusqu'au retour, même si l'hébergement est arrêté entre-temps.
    if (const std::shared_ptr<TrayHost> self = host ? host->weak_from_this().lock() : nullptr) {
        if (message == WM_COPYDATA) {
            return self->OnCopyData(wParam, lParam);
        }
        // Commandes destinées à la barre des tâches par d'autres programmes.
        if (message == WM_COMMAND || (message >= WM_USER && message < WM_APP)) {
            return self->Forward(message, wParam, lParam);
        }
    }
    if (message == WM_CLOSE) {
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace seventaskbar
