#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace seventaskbar {

enum class Command {
    Run,       // lancement normal
    Restore,   // --restore : rétablir la barre native puis quitter
    EnableStartup,   // --enable-startup : lancer avec Windows, puis quitter
    DisableStartup,  // --disable-startup
    Settings,  // --settings : ouvrir les paramètres de la barre lancée
    Invalid,   // argument inconnu
};

struct CommandLine {
    Command command = Command::Invalid;
};

// Identifiant de processus : entier décimal strictement positif sur 32 bits.
std::optional<std::uint32_t> ParseProcessId(std::wstring_view text) noexcept;

// `args` ne contient pas le chemin de l'exécutable.
CommandLine ParseCommandLine(std::span<const std::wstring_view> args) noexcept;

}  // namespace seventaskbar
