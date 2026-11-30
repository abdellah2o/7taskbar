#pragma once

#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <string>

// Heure, état du système et « Afficher le bureau », par des API publiques.
// COM doit être initialisé.
namespace seventaskbar {

struct ClockText {
    std::wstring time;     // heure sans les secondes, au format de l'utilisateur
    std::wstring date;     // date courte
    std::wstring tooltip;  // date longue
};

ClockText ReadClock();

enum class NetworkKind { None, Wired, Wireless };

struct SystemStatus {
    bool hasAudio = false;
    bool muted = false;
    int volume = 0;  // 0 à 100
    NetworkKind network = NetworkKind::None;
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
    // Le réseau, plus coûteux à interroger, n'est relu qu'une fois sur trois.
    SystemStatus Read() noexcept;

private:
    // La sortie par défaut peut changer : elle est redemandée périodiquement.
    bool ReadVolume(float& level, BOOL& muted) noexcept;

    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> audio_;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume_;
    NetworkKind network_ = NetworkKind::None;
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
