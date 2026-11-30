#pragma once

namespace seventaskbar {

// Le mutex d'instance existe tant que la barre tourne.
inline constexpr wchar_t kInstanceMutexName[] = L"Local\\7taskbar.SingleInstance";
// Sérialise le masquage et la restauration entre les processus 7taskbar.
inline constexpr wchar_t kStateMutexName[] = L"Local\\7taskbar.NativeTaskbarState";
inline constexpr wchar_t kBarWindowClass[] = L"7taskbar.Bar";

// Messages de diagnostic en lecture seule, utilisés par les essais. wParam est
// l'indice du bouton (sauf pour le nombre de boutons).
inline constexpr unsigned kQueryButtonCountMessage = 0x8000 + 100;  // WM_APP + 100
// Première fenêtre du bouton, ou 0 (épingle non lancée).
inline constexpr unsigned kQueryButtonWindowMessage = kQueryButtonCountMessage + 1;
inline constexpr unsigned kQueryButtonWindowCountMessage = kQueryButtonCountMessage + 2;
// Bords gauche (mot bas) et droit (mot haut) du bouton, en pixels.
inline constexpr unsigned kQueryButtonSpanMessage = kQueryButtonCountMessage + 3;

}  // namespace seventaskbar
