#pragma once

#include <string>

namespace seventaskbar {

// Application épinglée. Au moins un de `target`, `appUserModelId` ou `shortcut`
// est renseigné.
struct Pin {
    std::wstring name;
    std::wstring target;          // exécutable ; vide pour une appli empaquetée
    std::wstring arguments;
    std::wstring appUserModelId;
    std::wstring shortcut;        // .lnk d'origine, pour un import

    bool launchable() const noexcept {
        return !target.empty() || !appUserModelId.empty() || !shortcut.empty();
    }

    friend bool operator==(const Pin&, const Pin&) = default;
};

}  // namespace seventaskbar
