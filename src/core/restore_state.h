#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace seventaskbar {

// Réglages de la barre native tels qu'ils étaient avant 7taskbar.
struct RestoreState {
    std::uint32_t appBarState = 0;  // valeur de ABM_GETSTATE

    friend constexpr bool operator==(const RestoreState&, const RestoreState&) = default;
};

std::string SerializeRestoreState(const RestoreState& state);

// Renvoie nullopt pour tout contenu tronqué ou inconnu.
std::optional<RestoreState> ParseRestoreState(std::string_view text) noexcept;

// Un état déjà enregistré prime toujours : s'il existe, c'est qu'une session
// précédente n'a pas restauré, et l'état courant est celui qu'elle a modifié.
constexpr RestoreState ChooseOriginalState(const std::optional<RestoreState>& saved,
                                           const RestoreState& current) noexcept {
    return saved ? *saved : current;
}

}  // namespace seventaskbar
