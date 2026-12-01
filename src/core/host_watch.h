#pragma once

#include <cstdint>
#include <optional>

namespace seventaskbar {

// Décide, à chaque vérification, s'il faut arrêter ou relancer l'hébergement des
// icônes de notification selon la présence de la barre de Windows (à qui
// l'hébergement retransmet tout). Les temps sont en millisecondes sur une
// horloge croissante quelconque.
//
// - hébergement actif, barre native introuvable : arrêt seulement si elle reste
//   introuvable `stopAfter` d'affilée (un raté passager ne coupe plus rien) ;
// - hébergement demandé mais inactif, barre native présente : relance, au plus
//   une tentative toutes les `retryEvery`.
class HostWatch {
public:
    enum class Action { None, Stop, Start };

    constexpr HostWatch(std::int64_t stopAfter, std::int64_t retryEvery) noexcept
        : stopAfter_(stopAfter), retryEvery_(retryEvery) {}

    constexpr Action Observe(bool wanted, bool running, bool nativeFound,
                             std::int64_t now) noexcept {
        if (running) {
            lastAttempt_.reset();
            if (nativeFound) {
                missingSince_.reset();
                return Action::None;
            }
            if (!missingSince_) {
                missingSince_ = now;
            }
            if (now - *missingSince_ < stopAfter_) {
                return Action::None;
            }
            missingSince_.reset();
            return Action::Stop;
        }
        missingSince_.reset();
        if (!wanted || !nativeFound) {
            return Action::None;
        }
        if (lastAttempt_ && now - *lastAttempt_ < retryEvery_) {
            return Action::None;
        }
        lastAttempt_ = now;
        return Action::Start;
    }

    // Depuis quand la barre native manque (hébergement actif), pour le journal.
    constexpr std::optional<std::int64_t> missingSince() const noexcept {
        return missingSince_;
    }

private:
    std::int64_t stopAfter_;
    std::int64_t retryEvery_;
    std::optional<std::int64_t> missingSince_;
    std::optional<std::int64_t> lastAttempt_;
};

}  // namespace seventaskbar
