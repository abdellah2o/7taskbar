#pragma once

#include <span>
#include <string_view>

namespace seventaskbar {

enum class Command {
    Run,      // lancement normal
    Restore,  // --restore : rétablir la barre native puis quitter
    Invalid,  // argument inconnu
};

// `args` ne contient pas le chemin de l'exécutable.
Command ParseCommandLine(std::span<const std::wstring_view> args) noexcept;

}  // namespace seventaskbar
