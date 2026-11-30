#pragma once

#include <cstdint>
#include <optional>

namespace seventaskbar {

// Couleur du verre (0xAARRGGBB) : colorisation DWM, ou à défaut couleur
// d'accentuation de Windows. La première échoue sur certains systèmes (valeur
// de registre absente, avec un thème personnalisé par exemple).
std::optional<std::uint32_t> QueryGlassColor() noexcept;

}  // namespace seventaskbar
