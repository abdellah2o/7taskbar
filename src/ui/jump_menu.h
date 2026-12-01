#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/geometry.h"
#include "render/jump_menu_paint.h"
#include "shell/icons.h"

namespace seventaskbar {

struct JumpMenuEntry {
    UINT id = 0;
    std::wstring label;
    JumpGlyph glyph = JumpGlyph::AppIcon;
    IconPtr icon;  // pour JumpGlyph::AppIcon
};

// Menu d'un bouton façon Windows 7, au-dessus du bouton (`button`, à l'écran) et
// de la barre (`barTop`). Attend le choix comme un menu Windows : souris,
// flèches, Entrée, Échap, clic ailleurs. Renvoie l'identifiant choisi, ou 0.
// La fenêtre au premier plan avant le menu le retrouve ensuite.
UINT ShowJumpMenu(HWND owner, const Rect& button, int barTop,
                  const std::vector<JumpMenuEntry>& entries,
                  std::uint32_t colorization) noexcept;

}  // namespace seventaskbar
