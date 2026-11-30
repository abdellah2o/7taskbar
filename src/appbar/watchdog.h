#pragma once

#include <cstdint>

namespace seventaskbar::watchdog {

// Lance `7taskbar.exe --watchdog` et attend qu'il soit prêt à surveiller le
// processus courant. Renvoie false s'il n'a pas pu démarrer.
bool Start() noexcept;

// Corps du processus de surveillance : attend la fin du processus parent puis
// restaure la barre native s'il ne l'a pas fait lui-même.
int Run(std::uint64_t parentHandle, std::uint64_t readyHandle) noexcept;

}  // namespace seventaskbar::watchdog
