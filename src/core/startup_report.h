#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace seventaskbar {

// Ce que 7taskbar a trouvé et mis en place à son lancement, pour le journal :
// à l'ouverture de session, combien de temps les icônes du bureau ont pu voir
// une zone de travail autre que la nôtre.
struct StartupReport {
    // Depuis le lancement de l'Explorateur, au lancement de 7taskbar (inconnu si
    // l'Explorateur n'a pas pu être interrogé).
    std::optional<std::int64_t> explorerAgeMs;
    bool nativeAutoHide = false;  // état trouvé, avant toute modification
    int workAreaBottom = 0;       // bas de la zone de travail trouvé
    int screenBottom = 0;
    std::int64_t reservedAfterMs = 0;   // place réservée, depuis le lancement
    std::int64_t activatedAfterMs = 0;  // barre prête, depuis le lancement
};

inline std::wstring FormatStartupReport(const StartupReport& report) {
    std::wstring text = L"Lancement : ";
    if (report.explorerAgeMs) {
        text += L"Explorateur lancé depuis " + std::to_wstring(*report.explorerAgeMs) +
                L" ms ; ";
    }
    text += report.nativeAutoHide ? L"barre de Windows en masquage automatique"
                                  : L"barre de Windows visible";
    text += L", zone de travail jusqu'à " + std::to_wstring(report.workAreaBottom) + L" sur " +
            std::to_wstring(report.screenBottom) + L" ; place réservée après " +
            std::to_wstring(report.reservedAfterMs) + L" ms, barre prête après " +
            std::to_wstring(report.activatedAfterMs) + L" ms";
    return text;
}

}  // namespace seventaskbar
