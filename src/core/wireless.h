#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace seventaskbar {

enum class NetworkKind {
    None,
    Wired,
    Wireless,
    Connecting,  // Wi-Fi en cours de connexion
};

// Où en est une carte Wi-Fi.
enum class WirelessLink { None, Connecting, Connected };

// Depuis l'état donné par Windows (WLAN_INTERFACE_STATE, valeurs publiques).
constexpr WirelessLink LinkFromState(int state) noexcept {
    switch (state) {
        case 1:  // connectée
        case 2:  // réseau ad hoc formé
            return WirelessLink::Connected;
        case 5:  // association
        case 6:  // découverte des réglages du réseau
        case 7:  // authentification
            return WirelessLink::Connecting;
        default:
            return WirelessLink::None;
    }
}

inline constexpr int kSignalBars = 5;

// Barres allumées pour une qualité de 0 à 100 : une par tranche de 20 entamée.
constexpr int BarsFromQuality(int quality) noexcept {
    return (std::clamp(quality, 0, 100) + 19) / 20;
}

// Qualité d'après la puissance reçue, selon la règle documentée par Microsoft :
// 0 à -100 dBm, 100 à -50 dBm, linéaire entre les deux.
constexpr int QualityFromRssi(int dbm) noexcept {
    return (std::clamp(dbm, -100, -50) + 100) * 2;
}

// Pendant une connexion, les barres s'allument une par une, puis tout s'éteint et
// recommence. Nombre de barres allumées `elapsed` ms après le début.
inline constexpr int kConnectingStepMs = 250;
constexpr int ConnectingBars(std::int64_t elapsed) noexcept {
    return static_cast<int>(std::max<std::int64_t>(elapsed, 0) / kConnectingStepMs %
                            (kSignalBars + 1));
}

// Décide de ce que montre l'indicateur réseau. Les temps sont en millisecondes sur
// une horloge croissante quelconque.
//
// - carte en cours de connexion, ou connectée sans que Windows ait encore configuré
//   le réseau (au plus `configure`) : connexion en cours ;
// - réseau Wi-Fi sans force lisible : la dernière connue, sinon connexion en cours,
//   pendant `patience` ; ensuite, force inconnue.
class WirelessTracker {
public:
    struct View {
        NetworkKind kind = NetworkKind::None;
        int bars = -1;  // 0 à 5 ; -1 : force inconnue

        friend constexpr bool operator==(const View&, const View&) = default;
    };

    constexpr WirelessTracker(std::int64_t configure, std::int64_t patience) noexcept
        : configure_(configure), patience_(patience) {}

    // `routed` : réseau configuré par Windows (None, Wired ou Wireless).
    constexpr View Observe(NetworkKind routed, WirelessLink link, std::optional<int> quality,
                           std::int64_t now) noexcept {
        if (routed == NetworkKind::Wired) {
            Forget();
            return {NetworkKind::Wired};
        }
        if (link == WirelessLink::Connecting) {
            Forget();
            return {NetworkKind::Connecting};
        }
        if (routed != NetworkKind::Wireless) {
            const std::optional<std::int64_t> since = joinedAt_;
            Forget();
            if (link != WirelessLink::Connected) {
                return {};
            }
            joinedAt_ = since.value_or(now);
            return {now - *joinedAt_ < configure_ ? NetworkKind::Connecting
                                                  : NetworkKind::None};
        }
        joinedAt_.reset();
        if (quality) {
            unreadableSince_.reset();
            bars_ = BarsFromQuality(*quality);
            return {NetworkKind::Wireless, *bars_};
        }
        if (!unreadableSince_) {
            unreadableSince_ = now;
        }
        if (now - *unreadableSince_ >= patience_) {
            bars_.reset();
            return {NetworkKind::Wireless, -1};
        }
        return bars_ ? View{NetworkKind::Wireless, *bars_} : View{NetworkKind::Connecting};
    }

private:
    constexpr void Forget() noexcept {
        joinedAt_.reset();
        unreadableSince_.reset();
        bars_.reset();
    }

    std::int64_t configure_;
    std::int64_t patience_;
    std::optional<std::int64_t> joinedAt_;         // connectée, réseau pas encore configuré
    std::optional<std::int64_t> unreadableSince_;  // force illisible
    std::optional<int> bars_;                      // dernière force connue
};

}  // namespace seventaskbar
