#pragma once

namespace seventaskbar {

// Le mutex d'instance existe tant que la barre tourne.
inline constexpr wchar_t kInstanceMutexName[] = L"Local\\7taskbar.SingleInstance";
// Sérialise le masquage et la restauration entre les processus 7taskbar.
inline constexpr wchar_t kStateMutexName[] = L"Local\\7taskbar.NativeTaskbarState";
inline constexpr wchar_t kBarWindowClass[] = L"7taskbar.Bar";

// Messages de diagnostic (lecture seule), utilisés par les tests manuels :
// nombre de boutons, puis fenêtre du bouton d'indice wParam.
inline constexpr unsigned kQueryTaskCountMessage = 0x8000 + 100;  // WM_APP + 100
inline constexpr unsigned kQueryTaskWindowMessage = kQueryTaskCountMessage + 1;

}  // namespace seventaskbar
