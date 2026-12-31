#pragma once

namespace seventaskbar {

// Lance un programme de Windows par son chemin complet (dossier System32).
void OpenSystemTool(const wchar_t* program, const wchar_t* arguments = nullptr) noexcept;
// Ouvre une page de l'ancien Panneau de configuration (« timedate.cpl »).
void OpenControlPanel(const wchar_t* page) noexcept;

}  // namespace seventaskbar
