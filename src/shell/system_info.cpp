#include "shell/system_info.h"

#include <winsock2.h>

#include <iphlpapi.h>

#include <endpointvolume.h>
#include <netlistmgr.h>
#include <shldisp.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

struct Route {
    NetworkKind kind = NetworkKind::None;
    std::optional<GUID> adapter;  // carte Wi-Fi
};

// Identifiant d'une carte, depuis son nom (« {GUID} »).
std::optional<GUID> AdapterId(const char* name) noexcept {
    wchar_t text[64] = {};
    for (std::size_t i = 0; name && name[i]; ++i) {
        if (i + 1 >= std::size(text)) {
            return std::nullopt;
        }
        text[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i]));
    }
    GUID id{};
    return SUCCEEDED(IIDFromString(text, &id)) ? std::optional<GUID>(id) : std::nullopt;
}

// Type de la première interface active qui a une passerelle. Interroge la
// configuration locale : aucun échange sur le réseau.
Route ReadNetwork() noexcept {
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer;
    constexpr ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST |
                            GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    try {
        for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
            buffer.resize(size);
            result = GetAdaptersAddresses(
                AF_UNSPEC, flags, nullptr,
                reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
        }
    } catch (...) {
        return {};
    }
    if (result != ERROR_SUCCESS) {
        return {};
    }
    Route found;
    for (const auto* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buffer.data()); a;
         a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress) {
            continue;
        }
        if (a->IfType == IF_TYPE_IEEE80211) {
            found = {NetworkKind::Wireless, AdapterId(a->AdapterName)};
        } else if (a->IfType == IF_TYPE_ETHERNET_CSMACD) {
            return {NetworkKind::Wired, std::nullopt};
        }
    }
    return found;
}

// Réseau connecté, de préférence avec accès à Internet, par la liste des
// réseaux de Windows (service local, aucun échange sur le réseau).
void ReadNetworkName(std::wstring& name, bool& internet) noexcept {
    name.clear();
    internet = false;
    ComPtr<INetworkListManager> manager;
    ComPtr<IEnumNetworks> networks;
    if (FAILED(CoCreateInstance(CLSID_NetworkListManager, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&manager))) ||
        FAILED(manager->GetNetworks(NLM_ENUM_NETWORK_CONNECTED, &networks)) || !networks) {
        return;
    }
    constexpr NLM_CONNECTIVITY kInternet = static_cast<NLM_CONNECTIVITY>(
        NLM_CONNECTIVITY_IPV4_INTERNET | NLM_CONNECTIVITY_IPV6_INTERNET);
    for (int guard = 0; guard < 32; ++guard) {
        ComPtr<INetwork> network;
        ULONG fetched = 0;
        if (networks->Next(1, &network, &fetched) != S_OK || fetched == 0) {
            break;
        }
        BSTR text = nullptr;
        NLM_CONNECTIVITY connectivity = NLM_CONNECTIVITY_DISCONNECTED;
        if (FAILED(network->GetName(&text)) || !text) {
            continue;
        }
        const bool online = SUCCEEDED(network->GetConnectivity(&connectivity)) &&
                            (connectivity & kInternet) != 0;
        if (name.empty() || (online && !internet)) {
            try {
                name = text;
            } catch (...) {
            }
            internet = online;
        }
        SysFreeString(text);
        if (internet) {
            break;
        }
    }
}

}  // namespace

ClockText ReadClock() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    ClockText text;
    wchar_t buffer[128];
    const int capacity = static_cast<int>(std::size(buffer));
    if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &now, nullptr, buffer,
                        capacity) > 0) {
        text.time = buffer;
    }
    if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &now, nullptr, buffer,
                        capacity, nullptr) > 0) {
        text.date = buffer;
    }
    if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &now, nullptr, buffer,
                        capacity, nullptr) > 0) {
        text.tooltip = buffer;
    }
    return text;
}

SystemStatusReader::SystemStatusReader() noexcept {
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&audio_));
}

bool SystemStatusReader::ReadVolume(float& level, BOOL& muted) noexcept {
    if (!volume_) {
        ComPtr<IMMDevice> device;
        if (!audio_ ||
            FAILED(audio_->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(
                __uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                reinterpret_cast<void**>(volume_.GetAddressOf())))) {
            return false;
        }
    }
    if (FAILED(volume_->GetMasterVolumeLevelScalar(&level)) ||
        FAILED(volume_->GetMute(&muted))) {
        volume_.Reset();  // périphérique retiré : nouvel essai au prochain passage
        return false;
    }
    return true;
}

SystemStatus SystemStatusReader::Read() noexcept {
    SystemStatus status;
    if (reads_ % 5 == 0) {
        volume_.Reset();
    }
    float level = 0.0f;
    BOOL muted = FALSE;
    if (ReadVolume(level, muted)) {
        status.hasAudio = true;
        status.muted = muted != FALSE;
        status.volume = static_cast<int>(std::lround(level * 100.0f));
    }

    const bool due = reads_++ % 3 == 0;
    if (due) {
        wireless_.Open();
    }
    const WirelessLink link = wireless_.Link(std::nullopt);
    const bool changed = link != link_ || network_.kind == NetworkKind::Connecting;
    link_ = link;
    if ((due || changed) && !readingNetwork_) {
        readingNetwork_ = true;
        const Route route = ReadNetwork();
        const bool routed = route.kind == NetworkKind::Wireless && route.adapter;
        const WirelessLink own = routed ? wireless_.Link(route.adapter) : link;
        const std::optional<int> quality = routed && own == WirelessLink::Connected
                                               ? wireless_.Quality(*route.adapter)
                                               : std::nullopt;
        network_ = tracker_.Observe(route.kind, own, quality,
                                    static_cast<std::int64_t>(GetTickCount64()));
        std::wstring name;
        bool internet = false;
        ReadNetworkName(name, internet);
        networkName_.swap(name);
        internet_ = internet;
        readingNetwork_ = false;
    }
    status.network = network_.kind;
    status.signalBars = network_.bars;
    try {
        status.networkName = networkName_;
    } catch (...) {
    }
    status.internet = internet_;

    SYSTEM_POWER_STATUS power{};
    // 128 : pas de batterie ; 255 : état inconnu.
    if (GetSystemPowerStatus(&power) && (power.BatteryFlag & 128) == 0 &&
        power.BatteryFlag != 255 && power.BatteryLifePercent <= 100) {
        status.hasBattery = true;
        status.battery = power.BatteryLifePercent;
        status.charging = power.ACLineStatus == 1;
    }
    return status;
}

void ToggleDesktop() noexcept {
    ComPtr<IShellDispatch4> shell;
    if (SUCCEEDED(CoCreateInstance(CLSID_Shell, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&shell)))) {
        shell->ToggleDesktop();
    }
}

}  // namespace seventaskbar
