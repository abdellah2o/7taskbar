#pragma once

#include <cstdint>
#include <optional>

namespace seventaskbar {

// Décide quand ouvrir, changer ou fermer ce qu'un survol fait apparaître. La clé
// désigne l'élément survolé, 0 aucun. Les temps sont en millisecondes sur une
// horloge croissante quelconque.
//
// - rien d'ouvert : l'élément doit rester survolé `openDelay` ;
// - quelque chose d'ouvert : passer à un autre élément change au bout de
//   `switchDelay` ;
// - plus rien de survolé : fermeture après `closeDelay`, ce qui laisse le temps
//   de rejoindre le panneau ouvert.
class HoverIntent {
public:
    constexpr HoverIntent(std::int64_t openDelay, std::int64_t switchDelay,
                          std::int64_t closeDelay) noexcept
        : openDelay_(openDelay), switchDelay_(switchDelay), closeDelay_(closeDelay) {}

    // `target` : élément survolé. `keep` : le curseur est sur le panneau ouvert,
    // qui doit rester tel quel.
    constexpr void Point(std::uint64_t target, bool keep, std::int64_t now) noexcept {
        if (dismissed_ != 0 && target != dismissed_) {
            dismissed_ = 0;
        }
        std::uint64_t wanted = target == dismissed_ ? 0 : target;
        if (keep) {
            wanted = shown_;
        }
        if (wanted == shown_) {
            deadline_.reset();
            pending_ = wanted;
            return;
        }
        if (deadline_ && pending_ == wanted) {
            return;  // l'attente en cours continue
        }
        pending_ = wanted;
        const std::int64_t delay = wanted == 0   ? closeDelay_
                                   : shown_ == 0 ? openDelay_
                                                 : switchDelay_;
        deadline_ = now + delay;
    }

    // Applique l'attente si elle est échue. Renvoie true si l'ouvert a changé.
    constexpr bool Tick(std::int64_t now) noexcept {
        if (!deadline_ || now < *deadline_) {
            return false;
        }
        deadline_.reset();
        shown_ = pending_;
        return true;
    }

    // Ouvre tout de suite (clic).
    constexpr void ShowNow(std::uint64_t key) noexcept {
        shown_ = pending_ = key;
        dismissed_ = 0;
        deadline_.reset();
    }

    // Ferme tout de suite. L'élément `ignore` ne rouvrira pas tant qu'il n'aura
    // pas été quitté.
    constexpr void Dismiss(std::uint64_t ignore = 0) noexcept {
        shown_ = pending_ = 0;
        dismissed_ = ignore;
        deadline_.reset();
    }

    constexpr std::uint64_t shown() const noexcept { return shown_; }
    constexpr std::optional<std::int64_t> deadline() const noexcept { return deadline_; }

private:
    std::int64_t openDelay_;
    std::int64_t switchDelay_;
    std::int64_t closeDelay_;
    std::uint64_t shown_ = 0;
    std::uint64_t pending_ = 0;
    std::uint64_t dismissed_ = 0;
    std::optional<std::int64_t> deadline_;
};

}  // namespace seventaskbar
