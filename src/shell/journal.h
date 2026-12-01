#pragma once

#include <string_view>

namespace seventaskbar {

// Ajoute une ligne horodatée (heure locale) à journal.txt, dans
// %LOCALAPPDATA%\7taskbar (ou SEVENTASKBAR_CONFIG_DIR s'il est défini, pour les
// essais). Sert à comprendre après coup les événements rares, comme l'arrêt de
// l'hébergement des icônes. Rien n'est envoyé ailleurs. Au-delà de 256 Ko, le
// fichier devient journal.ancien.txt et un nouveau commence. Les erreurs
// d'écriture sont ignorées.
void WriteJournal(std::wstring_view message) noexcept;

}  // namespace seventaskbar
