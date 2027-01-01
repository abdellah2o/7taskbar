#pragma once

#include <windows.h>

// Masquage et restauration de la barre native de Windows 11.
// Voir docs/native-taskbar.md.
namespace seventaskbar::native_taskbar {

// Propriété des fenêtres de 7taskbar qui portent le nom de classe de la barre
// native (hébergement de la zone de notification) : elles doivent être ignorées.
inline constexpr wchar_t kOwnWindowProperty[] = L"7taskbar.OwnTrayWindow";

// La barre principale de Windows, ou nullptr.
HWND FindNative() noexcept;

// La barre native est en masquage automatique (elle ne réserve alors aucune place).
bool IsAutoHide() noexcept;

// Fait reculer notre fenêtre d'hébergement le temps d'un appel SHAppBarMessage
// fait par 7taskbar lui-même. Lors des essais, ces appels passés à travers elle
// répondaient « succès » sans effet (ceux des autres programmes passaient). Sans
// hébergement, la garde ne fait rien.
class DirectShellCall {
public:
    DirectShellCall() noexcept;
    ~DirectShellCall();
    DirectShellCall(const DirectShellCall&) = delete;
    DirectShellCall& operator=(const DirectShellCall&) = delete;

private:
    HWND lowered_ = nullptr;
};

// Enregistre l'état d'origine sur disque, puis active le masquage automatique
// et masque les fenêtres de la barre. Ne modifie rien si l'enregistrement échoue.
bool Hide() noexcept;

// Affiche la barre à la place de la nôtre, sans masquage automatique : elle réserve
// alors sa propre place. L'état d'origine reste enregistré ; Hide la remasque. Renvoie
// false si la barre est introuvable, ou si elle n'avait pas été masquée par Hide.
bool ShowInstead() noexcept;

// Cache ses fenêtres, et rien d'autre, sans attendre l'Explorateur : avant un Hide, qui
// prend son temps.
void HideWindows() noexcept;

// Remasque la barre si l'Explorateur l'a réaffichée. Sans effet si aucun état
// n'est enregistré (une restauration a eu lieu).
void EnforceHidden() noexcept;

// Réaffiche la barre et rétablit l'état enregistré. Sans état enregistré, se
// contente de réafficher les fenêtres. Renvoie false si la restauration n'a pas
// pu être confirmée ; l'état reste alors sur disque pour un nouvel essai.
bool Restore() noexcept;

bool HasSavedState() noexcept;

// Réapplique le réglage d'origine de la dernière restauration réussie. Windows
// n'enregistre pas ce réglage tout de suite : après un plantage de l'Explorateur,
// il peut revenir au masquage automatique alors que tout avait été restauré.
// Réservé à --restore, demandé par l'utilisateur. Sans effet si un état est
// encore en attente ou si aucune restauration n'a eu lieu.
bool ReapplyLastRestored() noexcept;

}  // namespace seventaskbar::native_taskbar
