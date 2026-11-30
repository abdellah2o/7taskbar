#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "core/pin.h"
#include "shell/icons.h"

// Applications : épingles, lancement, noms. COM doit être initialisé.
namespace seventaskbar {

// Ce qu'il faudrait épingler pour relancer l'application de cette fenêtre.
Pin PinFromWindow(const WindowIdentity& identity);

// Nom à afficher pour l'application.
std::wstring AppName(const Pin& pin);

IconPtr PinIcon(IconLoader& icons, const Pin& pin, int size);

// Lance une nouvelle instance.
bool LaunchPin(HWND owner, const Pin& pin) noexcept;

// Épingles de la barre de Windows 11 (raccourcis .lnk), lues sans les modifier.
std::vector<Pin> ReadWindowsPins();

}  // namespace seventaskbar
