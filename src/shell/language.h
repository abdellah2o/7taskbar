#pragma once

#include <windows.h>

#include <string>
#include <vector>

// Langues de saisie, par les API publiques du clavier (sans crochet ni
// injection).
namespace seventaskbar {

struct InputLanguage {
    HKL layout = nullptr;
    std::wstring abbreviation;  // « FR »
    std::wstring name;          // « Français (France) »
};

// Langues de saisie installées, dans l'ordre de Windows.
std::vector<InputLanguage> InputLanguages();

// Langue de saisie d'une fenêtre (celle de son fil).
HKL LayoutOf(HWND window) noexcept;

// Description d'une langue de saisie (abréviation vide si inconnue).
InputLanguage DescribeLayout(HKL layout);

// Demande à la fenêtre de passer à cette langue de saisie, comme le fait le
// menu de langue de Windows.
void RequestLayout(HWND window, HKL layout) noexcept;

}  // namespace seventaskbar
