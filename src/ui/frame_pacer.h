#pragma once

#include <windows.h>

#include <atomic>
#include <thread>

namespace seventaskbar {

// Envoie un message à une fenêtre à intervalle régulier, à la fréquence voulue
// (celle de l'écran : 144 fois par seconde à 144 Hz). Un fil d'exécution dédié
// attend sur un minuteur haute résolution : les minuteurs ordinaires ne
// descendent pas sous environ 15,6 ms, et la précision des minuteurs du reste
// du système n'est pas modifiée. Un message n'est pas renvoyé tant que le
// précédent n'a pas été traité (pas d'accumulation si la barre est occupée).
class FramePacer {
public:
    FramePacer() = default;
    ~FramePacer() { Stop(); }
    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;

    // Démarre, ou change de fréquence. `hz` : images par seconde.
    bool Start(HWND target, UINT message, double hz) noexcept;
    void Stop() noexcept;
    // À appeler en traitant le message : autorise le suivant.
    void Acknowledge() noexcept { pending_ = false; }
    bool running() const noexcept { return thread_.joinable(); }
    double hz() const noexcept { return hz_; }

private:
    void Run(HWND target, UINT message, double hz) noexcept;

    std::thread thread_;
    HANDLE stop_ = nullptr;
    std::atomic<bool> pending_{false};
    double hz_ = 0.0;
};

}  // namespace seventaskbar
