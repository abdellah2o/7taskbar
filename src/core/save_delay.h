#pragma once

#include <cstdint>
#include <optional>

namespace seventaskbar {

// Décide quand enregistrer un état qui change par à-coups : une fois qu'il est
// resté stable `quiet`, ou au plus tard `longest` après le premier changement, s'il
// ne se calme jamais. `revision` est un numéro qui change avec l'état. Les temps
// sont en millisecondes sur une horloge croissante quelconque.
class SaveDelay {
public:
    constexpr SaveDelay(std::int64_t quiet, std::int64_t longest) noexcept
        : quiet_(quiet), longest_(longest) {}

    // Renvoie true s'il faut enregistrer maintenant ; `revision` est alors
    // considérée comme enregistrée.
    constexpr bool Observe(std::uint64_t revision, std::int64_t now) noexcept {
        if (saved_ == revision) {
            changedSince_.reset();  // revenu à l'état enregistré, ou rien de neuf
            seen_ = revision;
            return false;
        }
        if (seen_ != revision) {
            seen_ = revision;
            seenAt_ = now;
        }
        if (!changedSince_) {
            changedSince_ = now;
        }
        if (now - seenAt_ < quiet_ && now - *changedSince_ < longest_) {
            return false;
        }
        saved_ = revision;
        changedSince_.reset();
        return true;
    }

    // Oublie tout : la prochaine révision, quelle qu'elle soit, est à enregistrer.
    constexpr void Reset() noexcept {
        saved_.reset();
        seen_.reset();
        changedSince_.reset();
    }

private:
    std::int64_t quiet_;
    std::int64_t longest_;
    std::optional<std::uint64_t> saved_;
    std::optional<std::uint64_t> seen_;
    std::int64_t seenAt_ = 0;
    std::optional<std::int64_t> changedSince_;
};

}  // namespace seventaskbar
