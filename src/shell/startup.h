#pragma once

// Démarrage avec Windows par la clé Run du compte de l'utilisateur : sans droits
// administrateur, et visible dans Gestionnaire des tâches > Démarrage.
namespace seventaskbar::startup {

// 7taskbar se lancera à l'ouverture de session : l'entrée existe et n'a pas été
// désactivée dans le Gestionnaire des tâches.
bool IsEnabled() noexcept;

// Inscrit l'exécutable courant (et lève une désactivation faite dans le
// Gestionnaire des tâches), ou retire l'entrée.
bool SetEnabled(bool enabled) noexcept;

}  // namespace seventaskbar::startup
