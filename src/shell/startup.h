#pragma once

// Démarrage avec Windows par une tâche planifiée « à l'ouverture de session »,
// limitée au compte de l'utilisateur et sans droits administrateur. Windows
// lance les entrées de la clé Run plusieurs secondes après l'Explorateur ; la
// tâche part dès l'ouverture de session. La clé Run reste un repli si le
// Planificateur refuse la tâche, et les anciennes inscriptions y sont reconnues.
namespace seventaskbar::startup {

// 7taskbar se lancera à l'ouverture de session : tâche présente et active, ou
// ancienne entrée Run non désactivée dans le Gestionnaire des tâches.
bool IsEnabled() noexcept;

// Inscrit l'exécutable courant (tâche planifiée, sinon clé Run), ou retire
// toute inscription.
bool SetEnabled(bool enabled) noexcept;

// Convertit une ancienne entrée Run active en tâche planifiée. Sans effet sinon.
// Renvoie vrai si une conversion a eu lieu.
bool MigrateFromRunKey() noexcept;

}  // namespace seventaskbar::startup
