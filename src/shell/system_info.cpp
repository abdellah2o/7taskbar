#include "shell/system_info.h"

#include <winsock2.h>

#include <iphlpapi.h>

#include <endpointvolume.h>
#include <shldisp.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {
namespace {

// Type de la première interface active qui a une passerelle. Interroge la
// configuration locale : aucun échange sur le réseau.
NetworkKind ReadNetwork() noexcept {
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
        return NetworkKind::None;
    }
    if (result != ERROR_SUCCESS) {
        return NetworkKind::None;
    }
    NetworkKind found = NetworkKind::None;
    for (const auto* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buffer.data()); a;
         a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress) {
            continue;
        }
        if (a->IfType == IF_TYPE_IEEE80211) {
            found = NetworkKind::Wireless;
        } else if (a->IfType == IF_TYPE_ETHERNET_CSMACD) {
            return NetworkKind::Wired;
        }
    }
    return found;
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

    if (reads_++ % 3 == 0) {
        network_ = ReadNetwork();
    }
    status.network = network_;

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
