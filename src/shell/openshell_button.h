#pragma once

#include <string>

#include "shell/icons.h"

namespace seventaskbar {

// Image du bouton Démarrer personnalisé d'Open-Shell (réglage « Bouton
// personnalisé »), lue dans ses paramètres à chaque changement. Aucune image
// n'est fournie par 7taskbar : c'est celle que l'utilisateur a choisie.
// Renvoie nullptr si Open-Shell n'a pas de bouton personnalisé ou si l'image
// est illisible.
IconPtr LoadOpenShellButton() noexcept;

// Empreinte bon marché du réglage (registre et date du fichier).
std::wstring OpenShellButtonFingerprint() noexcept;

}  // namespace seventaskbar
