#pragma once

#include <cstddef>
#include <cstdint>

namespace seventaskbar {

// Le Gestionnaire des tâches (onglet Démarrage) ne retire pas l'entrée de la clé
// Run : il note son choix dans
// HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run,
// une valeur binaire du même nom dont le premier octet est pair si l'entrée est
// active (02, 06) et impair si elle est désactivée (03, 07, suivi de la date).
// Comportement non documenté, observé sur Windows 10 et 11. Sans valeur, l'entrée
// est active.
constexpr bool StartupApprovedAllows(const std::uint8_t* data, std::size_t size) noexcept {
    return data == nullptr || size == 0 || (data[0] & 1u) == 0;
}

}  // namespace seventaskbar
