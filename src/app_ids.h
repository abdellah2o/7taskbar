#pragma once

namespace seventaskbar {

// Le mutex d'instance existe tant que la barre tourne.
inline constexpr wchar_t kInstanceMutexName[] = L"Local\\7taskbar.SingleInstance";
// Sérialise le masquage et la restauration entre les processus 7taskbar.
inline constexpr wchar_t kStateMutexName[] = L"Local\\7taskbar.NativeTaskbarState";
inline constexpr wchar_t kBarWindowClass[] = L"7taskbar.Bar";

}  // namespace seventaskbar
