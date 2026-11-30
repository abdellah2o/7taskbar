#pragma once

namespace seventaskbar::watchdog {

// Lance le programme de surveillance (7taskbar-garde.exe), qui restaurera la
// barre native si le processus courant disparaît, et attend qu'il soit prêt.
// Renvoie false s'il n'a pas pu démarrer.
bool Start() noexcept;

}  // namespace seventaskbar::watchdog
