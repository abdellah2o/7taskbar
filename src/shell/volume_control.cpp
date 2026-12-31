#include "shell/volume_control.h"

#include <initguid.h>

#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace seventaskbar {

bool VolumeControl::Open() noexcept {
    Close();
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                reinterpret_cast<void**>(volume_.GetAddressOf())))) {
        return false;
    }
    // Sans mesure du niveau, la fenêtre reste utilisable.
    device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_INPROC_SERVER, nullptr,
                     reinterpret_cast<void**>(meter_.GetAddressOf()));
    ComPtr<IPropertyStore> properties;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
        SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) {
        try {
            name_ = value.pwszVal;
        } catch (...) {
        }
    }
    PropVariantClear(&value);
    return true;
}

void VolumeControl::Close() noexcept {
    volume_.Reset();
    meter_.Reset();
    name_.clear();
}

bool VolumeControl::Read(State& state) noexcept {
    float level = 0.0f;
    BOOL muted = FALSE;
    if (!volume_ || FAILED(volume_->GetMasterVolumeLevelScalar(&level)) ||
        FAILED(volume_->GetMute(&muted))) {
        return false;
    }
    state.volume = std::clamp(static_cast<int>(std::lround(level * 100.0f)), 0, 100);
    state.muted = muted != FALSE;
    state.peak = 0.0f;
    if (meter_ && FAILED(meter_->GetPeakValue(&state.peak))) {
        state.peak = 0.0f;
    }
    return true;
}

bool VolumeControl::SetVolume(int volume) noexcept {
    return volume_ && SUCCEEDED(volume_->SetMasterVolumeLevelScalar(
                          static_cast<float>(std::clamp(volume, 0, 100)) / 100.0f, nullptr));
}

bool VolumeControl::SetMuted(bool muted) noexcept {
    return volume_ && SUCCEEDED(volume_->SetMute(muted ? TRUE : FALSE, nullptr));
}

}  // namespace seventaskbar
