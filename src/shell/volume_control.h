#pragma once

#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <string>
#include <utility>

namespace seventaskbar {

// Volume de la sortie audio par défaut. COM doit être initialisé.
class VolumeControl {
public:
    struct State {
        int volume = 0;     // 0 à 100
        bool muted = false;
        float peak = 0.0f;  // niveau du son en cours, 0 à 1, avant réglage du volume

        friend bool operator==(const State&, const State&) = default;
    };

    enum class Output { Same, Switched, None };

    VolumeControl() = default;
    // `devices` : liste d'appareils à la place de celle de Windows, pour les essais.
    explicit VolumeControl(Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices) noexcept
        : devices_(std::move(devices)) {}

    // (Re)prend la sortie par défaut. Échoue s'il n'y en a pas.
    bool Open() noexcept;
    // Passe à la sortie par défaut si ce n'est plus la même. Un casque branché est un
    // second appareil : l'ancien reste là, et répond toujours. None : aucune sortie
    // utilisable.
    Output Follow() noexcept;
    void Close() noexcept;
    // Échoue si la sortie a disparu ; Follow en reprend une.
    bool Read(State& state) noexcept;
    bool SetVolume(int volume) noexcept;
    bool SetMuted(bool muted) noexcept;
    // Nom complet de la sortie (« Haut-parleurs (Realtek Audio) »).
    const std::wstring& name() const noexcept { return name_; }

private:
    Microsoft::WRL::ComPtr<IMMDevice> DefaultDevice() noexcept;
    bool Attach(IMMDevice* device) noexcept;

    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices_;
    std::wstring id_;  // identifiant de la sortie prise
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume_;
    Microsoft::WRL::ComPtr<IAudioMeterInformation> meter_;
    std::wstring name_;
};

}  // namespace seventaskbar
