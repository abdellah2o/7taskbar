#pragma once

#include <windows.h>

#include <optional>

#include "core/wireless.h"

namespace seventaskbar {

// État et force du Wi-Fi, demandés au service local de Windows : aucun échange sur
// le réseau, et aucun appel soumis à l'autorisation de localisation.
class WirelessReader {
public:
    WirelessReader() = default;
    ~WirelessReader();
    WirelessReader(const WirelessReader&) = delete;
    WirelessReader& operator=(const WirelessReader&) = delete;

    // Ouvre le service s'il ne l'est pas. Échoue sans carte Wi-Fi ni service.
    bool Open() noexcept;
    bool opened() const noexcept { return service_ != nullptr; }
    // État de la carte `adapter`, ou, sans elle, de la plus avancée.
    WirelessLink Link(const std::optional<GUID>& adapter) noexcept;
    // Qualité du signal, de 0 à 100 ; vide si Windows ne la donne pas. À ne demander
    // que pour une carte connectée : pendant une déconnexion, Windows peut tarder.
    std::optional<int> Quality(const GUID& adapter) noexcept;

private:
    void Close() noexcept;

    HANDLE service_ = nullptr;
};

}  // namespace seventaskbar
