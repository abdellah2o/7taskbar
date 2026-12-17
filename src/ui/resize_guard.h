#pragma once

#include <windows.h>

#include <functional>

namespace seventaskbar {

// Ramène au-dessus de la barre une fenêtre qu'on vient d'agrandir vers le bas
// jusque sous elle (règle : ClampBottomResize, core/resize_clamp.h).
//
// Abonnement aux évènements « début » et « fin » de déplacement ou de
// redimensionnement des fenêtres de tous les programmes (SetWinEventHook,
// WINEVENT_OUTOFCONTEXT) : rien n'est injecté dans les autres processus, les
// évènements arrivent dans la file de messages de la barre. Entorse acceptée
// par l'utilisateur à la règle « pas de crochet global » (17/12/2026).
// Limites : la correction arrive au relâchement de la souris, pas pendant le
// glissement ; Windows refuse de redimensionner les fenêtres d'un programme lancé
// en administrateur.
class ResizeGuard {
public:
    // Haut de la barre à l'écran et écran où elle se trouve ; false si elle
    // n'est pas en place (cachée sous un plein écran, désactivée).
    using BarProvider = std::function<bool(int& barTop, HMONITOR& monitor)>;

    ResizeGuard() = default;
    ~ResizeGuard() { Stop(); }
    ResizeGuard(const ResizeGuard&) = delete;
    ResizeGuard& operator=(const ResizeGuard&) = delete;

    bool Start(BarProvider bar) noexcept;
    void Stop() noexcept;

private:
    static void CALLBACK OnEvent(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object,
                                 LONG child, DWORD thread, DWORD time) noexcept;
    void OnMoveSizeEnd(HWND window) noexcept;

    HWINEVENTHOOK hook_ = nullptr;
    BarProvider bar_;
    HWND tracked_ = nullptr;  // fenêtre dont le glissement a commencé
    RECT start_{};
};

}  // namespace seventaskbar
