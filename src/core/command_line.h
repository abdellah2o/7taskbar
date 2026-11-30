#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace seventaskbar {

enum class Command {
    Run,       // lancement normal
    Restore,   // --restore : rétablir la barre native puis quitter
    Watchdog,  // --watchdog <processus> <évènement> : usage interne
    EnableStartup,   // --enable-startup : lancer avec Windows, puis quitter
    DisableStartup,  // --disable-startup
    Invalid,   // argument inconnu
};

struct CommandLine {
    Command command = Command::Invalid;
    // Valeurs des handles hérités, uniquement pour Command::Watchdog.
    std::uint64_t parentHandle = 0;
    std::uint64_t readyHandle = 0;
};

// `args` ne contient pas le chemin de l'exécutable.
CommandLine ParseCommandLine(std::span<const std::wstring_view> args) noexcept;

}  // namespace seventaskbar
