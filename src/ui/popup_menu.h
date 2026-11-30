#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace seventaskbar {

struct MenuItem {
    UINT id = 0;  // 0 : séparateur
    std::wstring text;
    bool checked = false;
};

// Affiche un menu au-dessus du point donné et attend le choix. Renvoie 0 si le
// menu est fermé sans choix. La barre prend le premier plan le temps du menu,
// puis le rend si rien n'est choisi.
UINT ShowPopupMenu(HWND owner, POINT anchor, const std::vector<MenuItem>& items) noexcept;

// Texte d'une entrée venant de l'extérieur (titre de fenêtre) : abrégé, et sans
// que « & » crée un raccourci.
std::wstring MenuLabel(std::wstring_view text);

}  // namespace seventaskbar
