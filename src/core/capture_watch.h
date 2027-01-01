#pragma once

#include <cstdint>
#include <optional>

namespace seventaskbar {

// Règles de la capture des fenêtres sous la barre. Fermer une capture au moment où
// le programme capturé est arrêté de force peut ne jamais revenir (reproduit :
// docs/flou.md). Les temps sont en millisecondes sur une horloge croissante quelconque.

// Quand fermer la capture d'une fenêtre dont la barre n'a plus besoin : au bout de
// `delay`, compté de nouveau si la fenêtre disparaît entre-temps. Une fenêtre qui
// revient avant garde sa capture.
class CloseDelay {
public:
    explicit constexpr CloseDelay(std::int64_t delay) noexcept : delay_(delay) {}

    // `wanted` : la barre en a besoin ; `exists` : la fenêtre existe encore. Renvoie
    // true s'il faut fermer maintenant.
    constexpr bool Observe(bool wanted, bool exists, std::int64_t now) noexcept {
        if (wanted) {
            since_.reset();
            gone_ = false;
            return false;
        }
        if (!since_ || (!exists && !gone_)) {
            since_ = now;
        }
        gone_ = !exists;
        return now - *since_ >= delay_;
    }

    // Prochain moment où la réponse peut changer.
    constexpr std::optional<std::int64_t> deadline() const noexcept {
        return since_ ? std::optional<std::int64_t>(*since_ + delay_) : std::nullopt;
    }

private:
    std::int64_t delay_;
    std::optional<std::int64_t> since_;
    bool gone_ = false;
};

// Que faire d'un fil de capture bloqué dans Windows : l'abandonner et en démarrer un
// autre, au plus `restarts` fois, puis renoncer.
class StallWatch {
public:
    enum class Action { None, Restart, GiveUp };

    constexpr StallWatch(std::int64_t limit, int restarts) noexcept
        : limit_(limit), left_(restarts) {}

    // `busySince` : début de l'appel en cours, 0 si le fil attend du travail.
    constexpr Action Observe(std::int64_t busySince, std::int64_t now) noexcept {
        if (busySince == 0 || now - busySince < limit_) {
            return Action::None;
        }
        if (left_ == 0) {
            return Action::GiveUp;
        }
        --left_;
        return Action::Restart;
    }

private:
    std::int64_t limit_;
    int left_;
};

}  // namespace seventaskbar
