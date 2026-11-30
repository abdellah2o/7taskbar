#include "shell/window_actions.h"

#include "core/tasks.h"

namespace seventaskbar {
namespace {

// La fenêtre à activer peut être un dialogue modal possédé par `window`.
HWND ActivationTarget(HWND window) noexcept {
    const HWND popup = GetLastActivePopup(window);
    return popup && IsWindowVisible(popup) ? popup : window;
}

}  // namespace

void ClickTaskWindow(HWND window, bool active) noexcept {
    if (!IsWindow(window)) {
        return;
    }
    const bool canMinimize =
        (GetWindowLongPtrW(window, GWL_STYLE) & WS_MINIMIZEBOX) != 0 &&
        IsWindowEnabled(window);

    switch (DecideClick(active, IsIconic(window) != FALSE, canMinimize)) {
        case ClickAction::Minimize:
            // WM_SYSCOMMAND respecte les applications qui interceptent la
            // réduction. SendNotifyMessage n'attend pas un autre processus, donc
            // une application bloquée ne bloque pas la barre. Ne pas poster le
            // message : posté depuis un autre processus, il a été ignoré lors
            // des essais (voir docs/m2.md).
            SendNotifyMessageW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
            return;
        case ClickAction::Restore:
            ShowWindowAsync(window, SW_RESTORE);
            break;
        case ClickAction::Activate:
            break;
    }
    // Le clic sur la barre nous donne le droit de changer le premier plan.
    const HWND target = ActivationTarget(window);
    if (!SetForegroundWindow(target)) {
        SwitchToThisWindow(target, TRUE);
    }
}

}  // namespace seventaskbar
