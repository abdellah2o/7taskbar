#pragma once

#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>

#include "core/wireless.h"
#include "shell/wireless.h"

// Heure, état du système et « Afficher le bureau », par des API publiques.
// COM doit être initialisé.
namespace seventaskbar {

struct ClockText {
    std::wstring time;     // heure sans les secondes, au format de l'utilisateur
    std::wstring date;     // date courte
    std::wstring tooltip;  // date longue
};

ClockText ReadClock();

struct SystemStatus {
    bool hasAudio = false;
    bool muted = false;
    int volume = 0;  // 0 à 100
    NetworkKind network = NetworkKind::None;
    int signalBars = -1;  // Wi-Fi : 0 à 5, -1 si la force est inconnue
    // Nom de la connexion tel que Windows l'affiche (pour le Wi-Fi, en général
    // le nom du réseau), vide s'il est inconnu, et accès à Internet.
    std::wstring networkName;
    bool internet = false;
    bool hasBattery = false;
    bool charging = false;
    int battery = 0;  // 0 à 100

    friend bool operator==(const SystemStatus&, const SystemStatus&) = default;
};

class SystemStatusReader {
public:
    SystemStatusReader() noexcept;
    // Le réseau, plus coûteux à interroger, n'est relu qu'une fois sur trois, ou
    // dès que le Wi-Fi change d'état et pendant toute une connexion.
    SystemStatus Read() noexcept;

private:
    // La sortie par défaut peut changer : elle est redemandée périodiquement.
    bool ReadVolume(float& level, BOOL& muted) noexcept;

    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> audio_;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume_;
    WirelessReader wireless_;
    WirelessLink link_ = WirelessLink::None;
    // Réseau configuré attendu 30 s au plus après la connexion ; force attendue 5 s.
    WirelessTracker tracker_{30000, 5000};
    WirelessTracker::View network_;
    std::wstring networkName_;
    bool internet_ = false;
    unsigned reads_ = 0;
    // L'appel au service des réseaux laisse passer des messages : une lecture
    // ne doit pas en relancer une autre.
    bool readingNetwork_ = false;
};

// Affiche le bureau, ou rétablit les fenêtres (IShellDispatch4).
void ToggleDesktop() noexcept;

}  // namespace seventaskbar
