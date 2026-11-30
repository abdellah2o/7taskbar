#pragma once

// Masquage et restauration de la barre native de Windows 11.
// Voir docs/native-taskbar.md.
namespace seventaskbar::native_taskbar {

// Enregistre l'état d'origine sur disque, puis active le masquage automatique
// et masque les fenêtres de la barre. Ne modifie rien si l'enregistrement échoue.
bool Hide() noexcept;

// Remasque la barre si l'Explorateur l'a réaffichée. Sans effet si aucun état
// n'est enregistré (une restauration a eu lieu).
void EnforceHidden() noexcept;

// Réaffiche la barre et rétablit l'état enregistré. Sans état enregistré, se
// contente de réafficher les fenêtres. Renvoie false si la restauration n'a pas
// pu être confirmée ; l'état reste alors sur disque pour un nouvel essai.
bool Restore() noexcept;

bool HasSavedState() noexcept;

}  // namespace seventaskbar::native_taskbar
