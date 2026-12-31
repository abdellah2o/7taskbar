#pragma once

namespace seventaskbar {

// Le mutex d'instance existe tant que la barre tourne.
inline constexpr wchar_t kInstanceMutexName[] = L"Local\\7taskbar.SingleInstance";
// Sérialise le masquage et la restauration entre les processus 7taskbar.
inline constexpr wchar_t kStateMutexName[] = L"Local\\7taskbar.NativeTaskbarState";
// Programme de surveillance, placé à côté de 7taskbar.exe.
inline constexpr wchar_t kGuardExecutable[] = L"7taskbar-garde.exe";
// Suivi de l'identifiant du processus surveillé : la surveillance est prête.
inline constexpr wchar_t kGuardReadyEventPrefix[] = L"Local\\7taskbar.GuardReady.";
inline constexpr wchar_t kBarWindowClass[] = L"7taskbar.Bar";
inline constexpr wchar_t kFlyoutWindowClass[] = L"7taskbar.Thumbnails";
inline constexpr wchar_t kPeekWindowClass[] = L"7taskbar.Peek";
inline constexpr wchar_t kJumpMenuWindowClass[] = L"7taskbar.JumpMenu";
inline constexpr wchar_t kOverflowWindowClass[] = L"7taskbar.Overflow";
inline constexpr wchar_t kVolumeWindowClass[] = L"7taskbar.Volume";
inline constexpr wchar_t kCalendarWindowClass[] = L"7taskbar.Calendar";
// Bouton « Masquer » posé sur la barre de Windows remontée.
inline constexpr wchar_t kNativeHideButtonClass[] = L"7taskbar.NativeHide";
// Fenêtre invisible qui garde la barre de Windows affichée (NativeKeeper).
inline constexpr wchar_t kNativeKeeperClass[] = L"7taskbar.NativeKeeper";
// Propriété d'une fenêtre à nous qui n'a pas de bouton dans notre barre.
inline constexpr wchar_t kNotTaskProperty[] = L"7taskbar.NotTask";
// Ombre des deux précédentes et bulle du volume : jamais cliquables.
inline constexpr wchar_t kLayerWindowClass[] = L"7taskbar.Layer";

// Messages de diagnostic en lecture seule, utilisés par les essais. wParam est
// l'indice du bouton (sauf pour le nombre de boutons).
inline constexpr unsigned kQueryButtonCountMessage = 0x8000 + 100;  // WM_APP + 100
// Première fenêtre du bouton, ou 0 (épingle non lancée).
inline constexpr unsigned kQueryButtonWindowMessage = kQueryButtonCountMessage + 1;
inline constexpr unsigned kQueryButtonWindowCountMessage = kQueryButtonCountMessage + 2;
// Bords gauche (mot bas) et droit (mot haut) du bouton, en pixels.
inline constexpr unsigned kQueryButtonSpanMessage = kQueryButtonCountMessage + 3;

// Même chose pour le panneau des miniatures : nombre affiché (0 s'il est fermé),
// puis, par indice, la fenêtre et les centres à l'écran de l'image et du bouton
// de fermeture (x en mot bas, y en mot haut).
inline constexpr unsigned kQueryFlyoutCountMessage = 0x8000 + 120;
inline constexpr unsigned kQueryFlyoutWindowMessage = kQueryFlyoutCountMessage + 1;
inline constexpr unsigned kQueryFlyoutImageMessage = kQueryFlyoutCountMessage + 2;
inline constexpr unsigned kQueryFlyoutCloseMessage = kQueryFlyoutCountMessage + 3;

// Zone de droite : nombre d'éléments ; type et centre d'un élément ; nombre
// d'icônes hébergées (-1 si l'hébergement est inactif).
inline constexpr unsigned kQueryZoneCountMessage = 0x8000 + 140;
inline constexpr unsigned kQueryZoneItemMessage = kQueryZoneCountMessage + 1;
inline constexpr unsigned kQueryHostedCountMessage = kQueryZoneCountMessage + 2;

// Nombre d'images du dessous de la barre composées depuis le lancement
// (fenêtres floutées sous la barre) : sert à mesurer la cadence réelle.
inline constexpr unsigned kQueryBehindFramesMessage = 0x8000 + 160;

// Ouvre la fenêtre des paramètres (envoyé par « 7taskbar.exe --settings »).
inline constexpr unsigned kShowSettingsMessage = 0x8000 + 161;

}  // namespace seventaskbar
