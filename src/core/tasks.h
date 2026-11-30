#pragma once

#include <algorithm>
#include <vector>

namespace seventaskbar {

// Ce qu'il faut savoir d'une fenêtre pour décider si elle a un bouton.
struct WindowTraits {
    bool visible = false;
    bool hasOwner = false;
    bool toolWindow = false;  // WS_EX_TOOLWINDOW
    bool appWindow = false;   // WS_EX_APPWINDOW
    bool noActivate = false;  // WS_EX_NOACTIVATE
    bool cloaked = false;     // DWMWA_CLOAKED
    bool onCurrentDesktop = true;
};

// Règles de l'ancienne barre des tâches.
constexpr bool IsTaskbarWindow(const WindowTraits& w) noexcept {
    if (!w.visible || w.cloaked || !w.onCurrentDesktop || w.toolWindow) {
        return false;
    }
    return w.appWindow || (!w.hasOwner && !w.noActivate);
}

// Nouvel ordre des boutons : ceux qui restent gardent leur place, les nouveaux
// sont ajoutés à la fin dans l'ordre de `present`.
template <typename T>
std::vector<T> SyncOrder(const std::vector<T>& current, const std::vector<T>& present) {
    const auto contains = [](const std::vector<T>& list, const T& value) {
        return std::find(list.begin(), list.end(), value) != list.end();
    };
    std::vector<T> result;
    result.reserve(present.size());
    for (const T& value : current) {
        if (contains(present, value)) {
            result.push_back(value);
        }
    }
    for (const T& value : present) {
        if (!contains(result, value)) {
            result.push_back(value);
        }
    }
    return result;
}

enum class ClickAction { Activate, Restore, Minimize };

// Clic sur le bouton d'une fenêtre.
constexpr ClickAction DecideClick(bool active, bool minimized, bool canMinimize) noexcept {
    if (minimized) {
        return ClickAction::Restore;
    }
    return active && canMinimize ? ClickAction::Minimize : ClickAction::Activate;
}

}  // namespace seventaskbar
