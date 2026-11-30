#pragma once

// Démarrage avec Windows par la clé Run du compte de l'utilisateur : sans droits
// administrateur, et visible dans Gestionnaire des tâches > Démarrage.
namespace seventaskbar::startup {

// L'entrée existe. Elle peut avoir été désactivée dans le Gestionnaire des
// tâches, ce que cette fonction ne voit pas.
bool IsEnabled() noexcept;

// Inscrit l'exécutable courant, ou retire l'entrée.
bool SetEnabled(bool enabled) noexcept;

}  // namespace seventaskbar::startup
