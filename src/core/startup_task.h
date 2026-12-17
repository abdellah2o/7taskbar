#pragma once

#include <string>
#include <string_view>

namespace seventaskbar {

// Nom de la tâche planifiée qui lance 7taskbar à l'ouverture de session : une
// par compte, dans le dossier racine du Planificateur de tâches. Le nom de compte
// peut arriver sous la forme DOMAINE\nom ; « \ » est interdit dans un nom de tâche.
inline std::wstring StartupTaskName(std::wstring_view account) {
    const std::size_t slash = account.find_last_of(L'\\');
    std::wstring_view user =
        slash == std::wstring_view::npos ? account : account.substr(slash + 1);
    std::wstring name = L"7taskbar";
    if (!user.empty()) {
        name += L" (";
        for (const wchar_t c : user) {
            // Autres caractères refusés par le Planificateur.
            name += (c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' ||
                     c == L'<' || c == L'>' || c == L'|')
                        ? L'_'
                        : c;
        }
        name += L')';
    }
    return name;
}

// Ancienne inscription (clé Run) : elle est convertie en tâche planifiée si elle
// est active et qu'aucune tâche n'existe encore. Une entrée désactivée dans le
// Gestionnaire des tâches reste telle quelle : c'est un choix de l'utilisateur.
constexpr bool ShouldMigrateRunEntry(bool taskExists, bool runPresent,
                                     bool runApproved) noexcept {
    return !taskExists && runPresent && runApproved;
}

}  // namespace seventaskbar
