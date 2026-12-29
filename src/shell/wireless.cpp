#include "shell/wireless.h"

#include <wlanapi.h>

#include <algorithm>
#include <cstddef>

namespace seventaskbar {
namespace {

// Version du service demandée : celle de Windows Vista et suivants.
constexpr DWORD kClientVersion = 2;

// Réponse du service, libérée à la sortie.
struct Reply {
    void* data = nullptr;
    DWORD size = 0;

    Reply() = default;
    ~Reply() {
        if (data) {
            WlanFreeMemory(data);
        }
    }
    Reply(const Reply&) = delete;
    Reply& operator=(const Reply&) = delete;

    DWORD Ask(HANDLE service, const GUID& adapter, WLAN_INTF_OPCODE what) noexcept {
        const DWORD error =
            WlanQueryInterface(service, &adapter, what, nullptr, &size, &data, nullptr);
        return error == ERROR_SUCCESS && !data ? ERROR_INVALID_DATA : error;
    }
};

}  // namespace

WirelessReader::~WirelessReader() { Close(); }

void WirelessReader::Close() noexcept {
    if (service_) {
        WlanCloseHandle(service_, nullptr);
        service_ = nullptr;
    }
}

bool WirelessReader::Open() noexcept {
    DWORD version = 0;
    if (!service_ &&
        WlanOpenHandle(kClientVersion, nullptr, &version, &service_) != ERROR_SUCCESS) {
        service_ = nullptr;
    }
    return service_ != nullptr;
}

WirelessLink WirelessReader::Link(const std::optional<GUID>& adapter) noexcept {
    if (!service_) {
        return WirelessLink::None;
    }
    WLAN_INTERFACE_INFO_LIST* list = nullptr;
    if (WlanEnumInterfaces(service_, nullptr, &list) != ERROR_SUCCESS || !list) {
        Close();  // service relancé : rouvert à la prochaine lecture complète
        return WirelessLink::None;
    }
    WirelessLink best = WirelessLink::None;
    for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
        const WLAN_INTERFACE_INFO& item = list->InterfaceInfo[i];
        const WirelessLink link = LinkFromState(static_cast<int>(item.isState));
        if (adapter && IsEqualGUID(item.InterfaceGuid, *adapter)) {
            best = link;
            break;
        }
        if (!adapter) {
            best = std::max(best, link);
        }
    }
    WlanFreeMemory(list);
    return best;
}

std::optional<int> WirelessReader::Quality(const GUID& adapter) noexcept {
    if (!service_) {
        return std::nullopt;
    }
    // Demande documentée comme ne nécessitant pas la localisation (docs/m6.md). `wlan_intf_opcode_current_connection` serait refusée sans elle.
    Reply quality;
    const DWORD error =
        quality.Ask(service_, adapter, wlan_intf_opcode_realtime_connection_quality);
    if (error == ERROR_SUCCESS &&
        quality.size >= offsetof(WLAN_REALTIME_CONNECTION_QUALITY, ulRxRate)) {
        const auto* q = static_cast<const WLAN_REALTIME_CONNECTION_QUALITY*>(quality.data);
        return static_cast<int>(std::min<ULONG>(q->ulLinkQuality, 100));
    }
    // Carte en train de se déconnecter : la demande suivante attendrait la fin de la
    // déconnexion (421 ms relevées), sur le fil de la barre.
    if (error == ERROR_INVALID_STATE) {
        return std::nullopt;
    }
    // Windows 11 plus ancien, qui ne connaît pas la première demande.
    Reply power;
    if (power.Ask(service_, adapter, wlan_intf_opcode_rssi) == ERROR_SUCCESS &&
        power.size >= sizeof(LONG)) {
        return QualityFromRssi(static_cast<int>(*static_cast<const LONG*>(power.data)));
    }
    return std::nullopt;
}

}  // namespace seventaskbar
